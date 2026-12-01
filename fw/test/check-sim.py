"""Сверяет JS-порт в docs/index.html с эталонными трассами C-кода (trace_c.txt, trace_side_c.txt).
Запускает страницу в Edge без окна; ничего не ставит.   python -I -X utf8 fw/test/check-sim.py"""
import pathlib, re, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
EDGE = [p for p in (pathlib.Path(r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"),
                    pathlib.Path(r"C:\Program Files\Microsoft\Edge\Application\msedge.exe")) if p.exists()]
if not EDGE:
    sys.exit("не найден msedge.exe")

page = (ROOT / "docs/index.html").read_text(encoding="utf-8")
probe = """<script>
{
  const pre = document.createElement("pre");
  pre.id = "trace-out";
  pre.textContent = "CORE " + mrTrace(0xC0FFEE, 3000).join(" ") + " SIDE " + sideTrace(0xC0FFEE, 3000).join(" ") + " END";
  document.body.appendChild(pre);
}
</script>
</body>"""
assert page.count("</body>") == 1
with tempfile.TemporaryDirectory() as tmp:
    f = pathlib.Path(tmp) / "sim-check.html"
    f.write_text(page.replace("</body>", probe), encoding="utf-8")
    out = subprocess.run([str(EDGE[0]), "--headless=new", "--disable-gpu", "--no-first-run", "--user-data-dir=" + str(pathlib.Path(tmp) / "profile"),
                          "--virtual-time-budget=30000", "--dump-dom", f.as_uri()],
                         capture_output=True, timeout=180).stdout.decode("utf-8", "replace")
m = re.search(r'<pre id="trace-out">CORE (.*?) SIDE (.*?) END</pre>', out, re.S)
if not m:
    sys.exit("страница не выдала трассы (ошибка в скрипте страницы?)")
ok = True
for name, got, ref in (("ядро дождя", m.group(1), "trace_c.txt"), ("полоска и шильдик", m.group(2), "trace_side_c.txt")):
    want = (ROOT / "fw/test" / ref).read_text().split()
    have = got.split()
    diff = next((i for i, (a, b) in enumerate(zip(have, want)) if a != b), None)
    same = have == want
    ok &= same
    print(f"{name}: {len(have)} кадров, " + ("совпадает с C покадрово" if same else f"РАСХОЖДЕНИЕ с кадра {diff}"))
sys.exit(0 if ok else 1)
