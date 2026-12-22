import re, sys
sys.stdout.reconfigure(encoding='utf-8')
T = "C:/Users/Administrator/AppData/Local/Temp/"


def dec(lit):
    inner = lit[1:-1]
    out = bytearray()
    i = 0
    while i < len(inner):
        c = inner[i]
        if c == '\\':
            if inner[i + 1] == 'n':
                out.append(10); i += 2
            else:
                out.append(int(inner[i + 1:i + 4], 8)); i += 4
        else:
            out.append(ord(c)); i += 1
    return bytes(out).decode('gb2312')


print("--- UI_LoadText table")
for l in open(T + "ui_texttab_zh.h"):
    m = re.match(r'\s*\[(\w+)\] = (".*"),', l)
    if m:
        print("  %-30s %s" % (m.group(1), dec(m.group(2)).replace("\n", "/")))
print("--- literals")
for l in open(T + "ui_text_zh.h"):
    m = re.match(r'#define (ZH_\w+)\s+(".*")', l)
    if m:
        print("  %-20s %s" % (m.group(1), dec(m.group(2)).replace("\n", "/")))
