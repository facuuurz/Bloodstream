// One outgoing TLS connection through SChannel, for RTMPS. Windows checks the certificate chain and the host name.
#define SECURITY_WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include "host.h"
#include <schannel.h>
#include <security.h>

#define ROOM 65536
static struct { SOCKET s; CredHandle cred; CtxtHandle ctx; bool have_cred, have_ctx; SecPkgContext_StreamSizes sz; uint8_t in[ROOM]; size_t in_n; uint8_t plain[ROOM]; size_t at, n; } T = { .s = INVALID_SOCKET };

static bool raw_send(const uint8_t *p, size_t n) {
    while (n) { int k = send(T.s, (const char *)p, (int)min(n, (size_t)1 << 20), 0); if (k <= 0) return false; p += k; n -= (size_t)k; }
    return true;
}
static int raw_recv(void) { // appends to T.in
    if (T.in_n == ROOM) return -1;
    int k = recv(T.s, (char *)T.in + T.in_n, (int)(ROOM - T.in_n), 0);
    if (k > 0) T.in_n += (size_t)k;
    return k;
}
void bobs_tls_close(void) {
    if (T.have_ctx && T.s != INVALID_SOCKET) {
        DWORD kind = SCHANNEL_SHUTDOWN; SecBuffer b = { sizeof kind, SECBUFFER_TOKEN, &kind }; SecBufferDesc d = { SECBUFFER_VERSION, 1, &b };
        if (ApplyControlToken(&T.ctx, &d) == SEC_E_OK) {
            DWORD fl = 0; SecBuffer o = { 0, SECBUFFER_TOKEN, NULL }; SecBufferDesc od = { SECBUFFER_VERSION, 1, &o };
            InitializeSecurityContextW(&T.cred, &T.ctx, NULL, ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM, 0, 0, NULL, 0, NULL, &od, &fl, NULL);
            if (o.pvBuffer) { raw_send(o.pvBuffer, o.cbBuffer); FreeContextBuffer(o.pvBuffer); }
        }
        shutdown(T.s, SD_SEND);
    }
    if (T.have_ctx) DeleteSecurityContext(&T.ctx);
    if (T.have_cred) FreeCredentialsHandle(&T.cred);
    if (T.s != INVALID_SOCKET) closesocket(T.s);
    T.have_ctx = T.have_cred = false; T.s = INVALID_SOCKET; T.in_n = T.at = T.n = 0;
}
static int32_t handshake(WCHAR *host) {
    SCHANNEL_CRED c = { .dwVersion = SCHANNEL_CRED_VERSION, .dwFlags = SCH_CRED_AUTO_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO | SCH_CRED_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT | SCH_CRED_IGNORE_NO_REVOCATION_CHECK | SCH_CRED_IGNORE_REVOCATION_OFFLINE };
    WCHAR pkg[] = UNISP_NAME_W; SECURITY_STATUS st = AcquireCredentialsHandleW(NULL, pkg, SECPKG_CRED_OUTBOUND, NULL, &c, NULL, NULL, &T.cred, NULL);
    if (st != SEC_E_OK) return fail_hr("TLS start", st);
    T.have_cred = true;
    const DWORD want = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM; DWORD got = 0;
    for (st = SEC_I_CONTINUE_NEEDED; st == SEC_I_CONTINUE_NEEDED || st == SEC_E_INCOMPLETE_MESSAGE;) {
        SecBuffer in[2] = { { (DWORD)T.in_n, SECBUFFER_TOKEN, T.in }, { 0, SECBUFFER_EMPTY, NULL } }, out = { 0, SECBUFFER_TOKEN, NULL }; SecBufferDesc id = { SECBUFFER_VERSION, 2, in }, od = { SECBUFFER_VERSION, 1, &out };
        if (T.have_ctx && (T.in_n == 0 || st == SEC_E_INCOMPLETE_MESSAGE) && raw_recv() <= 0) return fail(-1, "the server closed the connection during the TLS handshake");
        in[0].cbBuffer = (DWORD)T.in_n;
        st = InitializeSecurityContextW(&T.cred, T.have_ctx ? &T.ctx : NULL, host, want, 0, 0, T.have_ctx ? &id : NULL, 0, T.have_ctx ? NULL : &T.ctx, &od, &got, NULL);
        if (st == SEC_E_INCOMPLETE_MESSAGE) continue;
        if (st == SEC_E_OK || st == SEC_I_CONTINUE_NEEDED) {
            T.have_ctx = true;
            if (in[1].BufferType == SECBUFFER_EXTRA) { memmove(T.in, T.in + T.in_n - in[1].cbBuffer, in[1].cbBuffer); T.in_n = in[1].cbBuffer; } else T.in_n = 0;
        }
        if (out.pvBuffer) { bool ok = raw_send(out.pvBuffer, out.cbBuffer); FreeContextBuffer(out.pvBuffer); if (!ok) return fail(-1, "the TLS handshake was cut off"); }
    }
    if (st == SEC_E_UNTRUSTED_ROOT || st == CERT_E_UNTRUSTEDROOT) return fail(-2, "the server's certificate is not trusted");
    if (st == SEC_E_WRONG_PRINCIPAL || st == CERT_E_CN_NO_MATCH) return fail(-2, "the server's certificate is for another host");
    if (st == SEC_E_CERT_EXPIRED) return fail(-2, "the server's certificate has expired");
    if (st != SEC_E_OK) return fail_hr("TLS handshake", st);
    return QueryContextAttributesW(&T.ctx, SECPKG_ATTR_STREAM_SIZES, &T.sz) == SEC_E_OK ? 0 : fail(-1, "TLS stream setup failed");
}
int32_t bobs_tls_open(const uint8_t *hostname, size_t n, uint32_t port, uint32_t timeout_ms) {
    static bool up; WSADATA w; if (!up) { WSAStartup(MAKEWORD(2, 2), &w); up = true; }
    bobs_tls_close();
    WCHAR *host = wide(hostname, n), svc[8]; swprintf(svc, 8, L"%u", port & 0xffff);
    ADDRINFOW hint = { .ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM }, *all = NULL; int32_t r = -1;
    if (GetAddrInfoW(host, svc, &hint, &all)) { fail(-1, "no address for that server"); free(host); return -1; }
    for (ADDRINFOW *a = all; a && T.s == INVALID_SOCKET; a = a->ai_next) {
        SOCKET s = socket(a->ai_family, a->ai_socktype, a->ai_protocol); u_long on = 1;
        if (s == INVALID_SOCKET) continue;
        ioctlsocket(s, FIONBIO, &on);
        connect(s, a->ai_addr, (int)a->ai_addrlen);
        fd_set wr, ex; FD_ZERO(&wr); FD_SET(s, &wr); ex = wr; struct timeval tv = { (long)(timeout_ms / 1000), (long)(timeout_ms % 1000) * 1000 };
        if (select(0, NULL, &wr, &ex, &tv) == 1 && FD_ISSET(s, &wr)) { on = 0; ioctlsocket(s, FIONBIO, &on); T.s = s; } else closesocket(s);
    }
    FreeAddrInfoW(all);
    if (T.s == INVALID_SOCKET) fail(-1, "the server did not answer");
    else { DWORD t = timeout_ms; BOOL nd = TRUE; setsockopt(T.s, SOL_SOCKET, SO_RCVTIMEO, (char *)&t, sizeof t); setsockopt(T.s, SOL_SOCKET, SO_SNDTIMEO, (char *)&t, sizeof t); setsockopt(T.s, IPPROTO_TCP, TCP_NODELAY, (char *)&nd, sizeof nd); r = handshake(host); }
    free(host);
    if (r) bobs_tls_close();
    return r;
}
int32_t bobs_tls_send(const uint8_t *p, size_t n) {
    static uint8_t buf[ROOM];
    if (!T.have_ctx) return -1;
    size_t most = min((size_t)T.sz.cbMaximumMessage, (size_t)ROOM - T.sz.cbHeader - T.sz.cbTrailer);
    while (n) {
        size_t k = min(n, most); memcpy(buf + T.sz.cbHeader, p, k);
        SecBuffer b[4] = { { T.sz.cbHeader, SECBUFFER_STREAM_HEADER, buf }, { (DWORD)k, SECBUFFER_DATA, buf + T.sz.cbHeader }, { T.sz.cbTrailer, SECBUFFER_STREAM_TRAILER, buf + T.sz.cbHeader + k }, { 0, SECBUFFER_EMPTY, NULL } };
        SecBufferDesc d = { SECBUFFER_VERSION, 4, b };
        if (EncryptMessage(&T.ctx, 0, &d, 0) != SEC_E_OK || !raw_send(buf, (size_t)b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer)) return fail(-1, "the connection was lost");
        p += k; n -= k;
    }
    return 0;
}
int64_t bobs_tls_recv(uint8_t *out, size_t cap, uint32_t wait_ms) {
    if (!T.have_ctx) return -1;
    for (;;) {
        if (T.at < T.n) { size_t k = min(cap, T.n - T.at); memcpy(out, T.plain + T.at, k); T.at += k; return (int64_t)k; }
        if (T.in_n) {
            SecBuffer b[4] = { { (DWORD)T.in_n, SECBUFFER_DATA, T.in }, { 0, SECBUFFER_EMPTY, NULL }, { 0, SECBUFFER_EMPTY, NULL }, { 0, SECBUFFER_EMPTY, NULL } }; SecBufferDesc d = { SECBUFFER_VERSION, 4, b };
            SECURITY_STATUS st = DecryptMessage(&T.ctx, &d, 0, NULL);
            if (st == SEC_E_OK || st == SEC_I_RENEGOTIATE) {
                T.at = T.n = 0; size_t extra = 0; void *ep = NULL;
                for (int i = 0; i < 4; i++) { if (b[i].BufferType == SECBUFFER_DATA && b[i].cbBuffer) { memcpy(T.plain, b[i].pvBuffer, b[i].cbBuffer); T.n = b[i].cbBuffer; } if (b[i].BufferType == SECBUFFER_EXTRA) { extra = b[i].cbBuffer; ep = b[i].pvBuffer; } }
                if (st == SEC_I_RENEGOTIATE && extra) { // TLS 1.3 session tickets and key updates arrive this way
                    SecBuffer in[2] = { { (DWORD)extra, SECBUFFER_TOKEN, ep }, { 0, SECBUFFER_EMPTY, NULL } }, o = { 0, SECBUFFER_TOKEN, NULL }; SecBufferDesc id = { SECBUFFER_VERSION, 2, in }, od = { SECBUFFER_VERSION, 1, &o }; DWORD fl = 0;
                    InitializeSecurityContextW(&T.cred, &T.ctx, NULL, ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM, 0, 0, &id, 0, NULL, &od, &fl, NULL);
                    if (o.pvBuffer) { raw_send(o.pvBuffer, o.cbBuffer); FreeContextBuffer(o.pvBuffer); }
                    if (in[1].BufferType == SECBUFFER_EXTRA) { ep = (uint8_t *)ep + extra - in[1].cbBuffer; extra = in[1].cbBuffer; } else extra = 0;
                }
                if (extra) memmove(T.in, ep, extra);
                T.in_n = extra;
                continue;
            }
            if (st == SEC_I_CONTEXT_EXPIRED) return -1;
            if (st != SEC_E_INCOMPLETE_MESSAGE) { fail_hr("TLS record", st); return -1; }
        }
        fd_set rd; FD_ZERO(&rd); FD_SET(T.s, &rd); struct timeval tv = { (long)(wait_ms / 1000), (long)(wait_ms % 1000) * 1000 };
        int k = select(0, &rd, NULL, NULL, &tv);
        if (k == 0) return 0;
        if (k < 0 || raw_recv() <= 0) { fail(-1, "the server closed the connection"); return -1; }
    }
}
