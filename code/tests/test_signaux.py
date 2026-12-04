import os, pty, select, sys, time
EXE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "ocsh")
def session(lines, waits):
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "dumb"
        os.execv(EXE, [EXE])
    def lire(t):
        out, fin = b"", time.time() + t
        while time.time() < fin:
            r, _, _ = select.select([fd], [], [], 0.1)
            if r:
                try:
                    d = os.read(fd, 4096)
                except OSError:
                    break
                if not d:
                    break
                out += d
        return out.decode(errors="replace")
    lire(0.5)
    res = []
    for l, w in zip(lines, waits):
        os.write(fd, l)
        res.append(lire(w))
    try:
        os.kill(pid, 9)
        os.waitpid(pid, 0)
    except Exception:
        pass
    return res
ok = True
def check(nom, cond):
    global ok
    print(("PASS  " if cond else "FAIL  ") + nom)
    ok = ok and cond
r = session([b"sleep 20\n", b"\x03", b"say $?\n", b"say vivant\n"], [0.4, 0.7, 0.5, 0.5])
check("Ctrl+C tue la commande en cours", "^C" in r[1])
check("le shell survit a Ctrl+C", "vivant" in r[3])
check("code de retour 130 apres Ctrl+C", "130" in r[2])
r = session([b"say hi -> cat &\n", b"sleep 1\n"], [0.8, 1.5])
check("pipeline en arriere-plan : [1] PID", "[1] " in r[0])
check("message Done apres la fin du job", "Done" in r[1])
print("TOUT PASSE" if ok else "ECHECS")
sys.exit(0 if ok else 1)
