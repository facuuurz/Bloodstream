"""A plain dark window showing a source file, so the demo desktop has something to zoom into."""
import re, sys, tkinter as tk

text = open(sys.argv[1], encoding="utf-8").read()
w = tk.Tk(); w.title("main.blood"); w.geometry("1240x780+340+120"); w.configure(bg="#0f1116")
t = tk.Text(w, bg="#0f1116", fg="#d9dce3", insertbackground="#ff4b5c", font=("Consolas", 14), borderwidth=0, padx=26, pady=20, spacing1=3)
t.pack(fill="both", expand=True); t.insert("1.0", text)
for name, color, rx in (("type", "#7fb4ff", r"\b[A-Z][A-Za-z0-9]*\b|\b(?:i64|u8|u64|bool|str)\b"), ("key", "#ff6b7a", r"\b(?:pub|priv|fn|struct|if|else|let|mut|return|namespace|provide|for|in|match|move|true|false)\b"), ("num", "#f5c542", r"\b\d+(?:i64|u64|u8)?\b"), ("note", "#6d7482", r"//.*")):
    t.tag_configure(name, foreground=color)
    for m in re.finditer(rx, text): t.tag_add(name, f"1.0+{m.start()}c", f"1.0+{m.end()}c")
w.mainloop()
