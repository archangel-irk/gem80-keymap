"""NuPhy Gem80: чтение/запись раскладки по протоколу VIA через raw HID (без сторонних пакетов).

  python -I via.py dump  backup.json   # сохранить все слои
  python -I via.py apply               # записать новый верхний ряд (слои Win: 2 и 3)
  python -I via.py restore backup.json # вернуть раскладку из бэкапа
  python -I via.py rgb [effect=43 bright=150 speed=100 hue=85 sat=255] [save]   # подсветка клавиш
  python -I via.py fx  [density=.. boost=.. tail=.. head=.. floor=.. glitch=.. react=.. bar=.. logo=..] [reset] [save]
                                       # настройки эффекта Matrix Rain (своя прошивка)
  python -I via.py sleep               # состояние сна: включён ли Fn+], погашена ли подсветка, сколько без нажатий
  python -I via.py bootkey            # повесить на Fn+Esc переход в загрузчик (для прошивки)
"""
import ctypes, json, sys
from ctypes import wintypes as wt

PATH = r"\\?\HID#VID_19F5&PID_3275&MI_01#A&C45549F&0&0000#{4d1e55b2-f16f-11cf-88cb-001111000030}"
ROWS, COLS = 6, 17

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
k32.CreateFileW.restype = wt.HANDLE
k32.CreateFileW.argtypes = [wt.LPCWSTR, wt.DWORD, wt.DWORD, ctypes.c_void_p, wt.DWORD, wt.DWORD, wt.HANDLE]
k32.WriteFile.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD), ctypes.c_void_p]
k32.ReadFile.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD), ctypes.c_void_p]
k32.CloseHandle.argtypes = [wt.HANDLE]


class Via:
    def __init__(self, path=PATH):
        self.h = k32.CreateFileW(path, 0xC0000000, 3, None, 3, 0, None)
        if self.h in (None, wt.HANDLE(-1).value):
            raise OSError(ctypes.get_last_error(), "не открыть HID-интерфейс клавиатуры")

    def cmd(self, *data):
        out = bytes([0]) + bytes(data).ljust(32, b"\0")
        n = wt.DWORD()
        if not k32.WriteFile(self.h, out, len(out), ctypes.byref(n), None):
            raise OSError(ctypes.get_last_error(), "WriteFile")
        buf = ctypes.create_string_buffer(33)
        if not k32.ReadFile(self.h, buf, 33, ctypes.byref(n), None):
            raise OSError(ctypes.get_last_error(), "ReadFile")
        resp = buf.raw[1:n.value]
        if resp[0] != data[0]:
            raise RuntimeError(f"неожиданный ответ {resp.hex()} на {bytes(data).hex()}")
        return resp

    def protocol(self):
        r = self.cmd(0x01)
        return (r[1] << 8) | r[2]

    def layers(self):
        return self.cmd(0x11)[1]

    def get(self, layer, row, col):
        r = self.cmd(0x04, layer, row, col)
        return (r[4] << 8) | r[5]

    def set(self, layer, row, col, kc):
        self.cmd(0x05, layer, row, col, kc >> 8, kc & 0xFF)

    def dump(self):
        return [[[self.get(l, r, c) for c in range(COLS)] for r in range(ROWS)] for l in range(self.layers())]


GUI, ALT = 0x0800, 0x0400
TRNS = 0x0001
F = lambda n: 0x39 + n  # F1..F12


def plan(v):
    """(layer, col) -> keycode для ряда 0. Медиа-коды берём из заводского слоя Fn (3)."""
    fn = [v.get(3, 0, c) for c in range(COLS)]
    base = {
        1: GUI | ALT | 0x05,   # F1  -> Win+Alt+B (HDR)
        2: F(2),               # F2
        3: GUI | 0x2B,         # F3  -> Win+Tab
        4: GUI | 0x16,         # F4  -> Win+S
        5: F(5),               # F5
        6: GUI | 0x11,         # F6  -> Win+N
        13: 0x68,              # F13
        14: GUI | 0x37,        # кот -> Win+.
    }
    for c in range(7, 13):     # F7..F12 -> медиа/громкость
        base[c] = fn[c]
    fnl = {
        1: F(1), 2: TRNS, 3: F(3), 4: F(4),
        5: GUI | ALT | 0x0E,   # Fn+F5 -> Win+Alt+K (mute микрофона)
        6: F(6),
        13: 0x48,              # Pause
        14: 0x47,              # Scroll Lock
    }
    for c in range(7, 13):
        fnl[c] = F(c)
    return {2: base, 3: fnl}


def main():
    mode = sys.argv[1]
    v = Via()
    print(f"VIA protocol {v.protocol()}, слоёв {v.layers()}")
    if mode == "dump":
        d = v.dump()
        json.dump(d, open(sys.argv[2], "w"))
        for l in (2, 3):
            print(f"слой {l} ряд 0:", " ".join(f"{k:04X}" for k in d[l][0]))
    elif mode == "apply":
        fn = [v.get(3, 0, c) for c in range(COLS)]
        media = fn[7:13]
        if any(k in (0, 1) or 0x3A <= k <= 0x45 for k in media):
            sys.exit(f"слой 3 не похож на заводской (F7..F12 = {[hex(k) for k in media]}), стоп")
        p = plan(v)
        for l, keys in p.items():
            for c, kc in keys.items():
                v.set(l, 0, c, kc)
        bad = [(l, c) for l, keys in p.items() for c, kc in keys.items() if v.get(l, 0, c) != kc]
        print("расхождения после записи:", bad or "нет")
        for l in (2, 3):
            print(f"слой {l} ряд 0:", " ".join(f"{v.get(l, 0, c):04X}" for c in range(COLS)))
    elif mode == "rgb":
        # rgb                     -> показать текущее
        # rgb effect=28 bright=150 speed=100 hue=85 sat=255 [save]
        # канал 3 = RGB matrix: 1 яркость, 2 эффект, 3 скорость, 4 цвет (hue, sat)
        ids = {"bright": 1, "effect": 2, "speed": 3}
        def show():
            cur = {k: v.cmd(0x08, 3, i)[3] for k, i in ids.items()}
            c = v.cmd(0x08, 3, 4)
            cur["hue"], cur["sat"] = c[3], c[4]
            print(cur)
            return cur
        cur = show()
        args = dict(a.split("=") for a in sys.argv[2:] if "=" in a)
        for k, i in ids.items():
            if k in args:
                v.cmd(0x07, 3, i, int(args[k]))
        if "hue" in args or "sat" in args:
            v.cmd(0x07, 3, 4, int(args.get("hue", cur["hue"])), int(args.get("sat", cur["sat"])))
        if "save" in sys.argv:
            v.cmd(0x09, 3)
        if args:
            show()
    elif mode == "fx":
        # Настройки эффекта Matrix Rain (своя прошивка, канал 0). Все значения 0..255.
        # fx                                  -> показать текущие
        # fx density=120 boost=48 tail=236 head=110 floor=0 glitch=64 react=20 bar=2 logo=4 [save]
        # fx reset [save]                     -> значения по умолчанию
        #   density  густота дождя в простое
        #   boost    насколько набор ускоряет и сгущает дождь
        #   tail     длина хвоста (больше = длиннее)
        #   head     белизна головы капли (0 = цвет дождя, 255 = белая)
        #   floor    фоновое свечение клавиш
        #   glitch   частота глитчей (0 = выключены)
        #   react    прибавка активности за одно нажатие
        #   bar      полоска над Esc: 0 бегущий огонёк, 1 источник (вспышка, когда капля падает на Esc),
        #            2 пульс (яркость = темп набора, вспышка на нажатие), 3 сигнал (мерцание)
        #   logo     шильдик: 0 один цвет, 1 градиент, 2 бегущий градиент, 3 шкала темпа набора,
        #            4 накал (тёмно-зелёный -> белый -> красный по темпу набора), 5 накал из темноты
        ids = {"density": 1, "boost": 2, "tail": 3, "head": 4, "floor": 5, "glitch": 6, "react": 7, "bar": 8, "logo": 9}
        defaults = {"density": 120, "boost": 48, "tail": 236, "head": 110, "floor": 0, "glitch": 64, "react": 20, "bar": 2, "logo": 4}
        def show():
            try:
                cur = {k: v.cmd(0x08, 0, i)[3] for k, i in ids.items()}
            except RuntimeError:
                sys.exit("клавиатура не знает этих настроек — похоже, стоит заводская прошивка")
            print(cur)
        show()
        args = {k: int(x) for k, x in (a.split("=") for a in sys.argv[2:] if "=" in a)}
        if "reset" in sys.argv:
            args = {**defaults, **args}
        unknown = set(args) - set(ids)
        if unknown or any(not 0 <= x <= 255 for x in args.values()):
            sys.exit(f"неизвестные параметры {sorted(unknown)} или значение вне 0..255")
        for k, x in args.items():
            v.cmd(0x07, 0, ids[k], x)
        if "save" in sys.argv:
            v.cmd(0x09, 0)
            print("сохранено в памяти клавиатуры")
        if args:
            show()
    elif mode == "sleep":
        # Состояние сна (своя прошивка, канал 0, значение 10, только чтение). Чтение счётчик простоя не сбрасывает.
        # По VIA клавиатура видна только по кабелю при работающем ПК, поэтому здесь наблюдается сон по простою:
        # через 6 минут без нажатий "подсветка" должна стать "погашена".
        try:
            r = v.cmd(0x08, 0, 10)
        except RuntimeError:
            sys.exit("клавиатура не отдаёт состояние сна — стоит заводская прошивка или сборка до исправления сна")
        idle = (r[4] << 8) | r[5]
        print("сон по простою (Fn+]):", "включён" if r[3] & 1 else "ВЫКЛЮЧЕН — включить: Fn+]")
        print("подсветка:", "погашена сном" if r[3] & 2 else "питание подано", "(спит до нажатия)" if r[3] & 4 else "")
        print("без нажатий:", "больше 655 с" if idle == 0xFFFF else f"{idle / 100:.0f} с")
    elif mode == "bootkey":
        # Временно вешает на Fn+Esc (слои 1 и 3) переход в загрузчик (QK_BOOT) — для прошивки.
        # Команду VIA "в загрузчик" (0x0B) прошивка NuPhy не обрабатывает, поэтому только так.
        # Нажатие Fn+Esc настройки не стирает. Назначение снимается само: после прошивки раскладка
        # сбрасывается, и её всё равно возвращают через restore. Передумал прошивать — тоже restore.
        for l in (1, 3):
            if v.get(l, 0, 0) in (0, 1, 0x7C00):
                v.set(l, 0, 0, 0x7C00)
            print(f"слой {l}, Fn+Esc = {v.get(l, 0, 0):04X}")
        print("теперь нажать Fn+Esc на клавиатуре — она уйдёт в загрузчик")
    elif mode == "restore":
        d = json.load(open(sys.argv[2]))
        for l, layer in enumerate(d):
            for r, row in enumerate(layer):
                for c, kc in enumerate(row):
                    if v.get(l, r, c) != kc:
                        v.set(l, r, c, kc)
        print("восстановлено")


main()
