#!/usr/bin/env python3
"""Generate the Chinese menu data for the F4HWN CN build.

  gen_menu_zh.py  App/ui/menu_list.def  App/ui/menu_zh.h

Writes
  menu_zh.h      ZH_<menu id> (level-2 item names), ZH_CAT_* (level-1 categories),
                 ZH_ACTION_OPT_* (side-key action names)
  menu_sub_zh.h  the gSubMenu_* option arrays (replace the English ones in ui/menu.c)

Limits that are checked (a problem stops the generator):
* level-2 item names (MenuListName[7]): at most 6 bytes = 3 Chinese characters, 48 columns
  (the list column is 48 columns, a Chinese character is 16 columns in the big font);
* level-1 category names (CategoryNames[9]): at most 8 bytes = 4 Chinese characters;
* option texts: at most the English row size, at most 3 lines (4+ lines switch the menu to
  the small font) and at most 5 Chinese characters = 80 columns per line;
* strings are written as C octal escapes (GB2312 bytes): the generated files are pure ASCII.

Most names follow the 6.3.0 CN release (白头佬); the 7.0.0 additions are translated here.
"""
import re, sys

# english name (as written in menu_list.def) -> Chinese
ITEMS = {
    "Step": "步进", "Power": "功率", "RxDCS": "收数亚", "RxCTCS": "收亚音",
    "TxDCS": "发数亚", "TxCTCS": "发亚音", "TxODir": "频差向", "TxOffs": "频差值",
    "W/N": "宽窄带", "Scramb": "加扰", "BusyCL": "繁忙锁", "Compnd": "音频扩",
    "Mode": "解调", "TXLock": "发射锁",
    "ChList": "存到表", "ChSave": "存信道", "ChDele": "删信道", "ChName": "信道名",
    "ScList": "列表扫", "ScPri": "优先扫", "PriCh1": "优先一", "PriCh2": "优先二",
    "ScnRev": "恢复扫", "NOAA-S": "气象",
    "F1Shrt": "侧一短", "F1Long": "侧一长", "F2Shrt": "侧二短", "F2Long": "侧二长",
    "M Long": "菜单长", "EShrt": "退出短", "ELong": "退出长",
    "KeyLck": "自动锁", "TxTOut": "发射时", "BatSav": "省电", "BatTxt": "电量",
    "Mic": "麦灵敏", "MicBar": "音波条", "ChDisp": "信道显", "POnMsg": "首屏",
    "BLTime": "背光", "BLMin": "背光低", "BLMax": "背光高", "BLTxRx": "收发亮",
    "Beep": "按键音", "Voice": "语音", "Roger": "发尾音", "STE": "消尾噪",
    "RP STE": "中继消", "1 Call": "一键呼", "ANI ID": "本机码",
    "UPCode": "前置码", "DWCode": "后置码", "PTT ID": "码发射", "D ST": "码侧听",
    "D Resp": "码响应", "D Hold": "码保持", "D Prel": "码延时", "D Decd": "码解码",
    "D List": "码列表", "D Live": "码接收",
    "VOX": "声控", "SysInf": "系统", "BatVol": "电池压", "RxMode": "双频",
    "Sql": "静噪",
    "SetPwr": "自定功",
    "SetPTT": "发射键", "SetTOT": "超时警",
    "SetEOT": "结束警",
    "SetCtr": "对比度", "SetInv": "屏反色", "SetLck": "锁键域", "SetMet": "信号表",
    "SetGUI": "界面",
    "SetRxA": "音色",
    "SetRxG": "噪声门",   # new in 7.0.0
    "SetTmr": "计时器", "SetOff": "休眠", "SetNFM": "超窄带", "SetVol": "音量增",
    "SetKey": "应急键", "SetNWR": "气象", "SetScn": "扫描", "SetSav": "屏保",
    "SetCfg": "配置",
    "SetFnt": "字体",     # new in 7.0.0
    "F Lock": "锁频", "Tx 200": "发200", "Tx 350": "发350", "Tx 500": "发500",
    "350 En": "三百兆", "ScraEn": "加扰开", "FrCali": "频率校", "BatCal": "校电压",
    "BatTyp": "电池型", "SetNav": "翻页键", "Reset": "恢复",
    "": "",
}

# CategoryNames (enum name in menu.h) -> Chinese, 4 characters
CATEGORIES = {
    "CAT_CHANNELS": "信道设置", "CAT_SCAN": "扫描设置", "CAT_KEYS": "按键设置",
    "CAT_POWER": "功耗设置", "CAT_DISPLAY": "显示设置", "CAT_TIMERS": "计时设置",
    "CAT_AUDIO": "音频设置", "CAT_RADIO": "射频设置", "CAT_DTMF": "双音多频",
    "CAT_SERVICE": "高级设置", "CAT_ALL": "全部设置",
}

# ---------------------------------------------------------------------------
# Sub-menu option arrays (gSubMenu_*), in the order of ui/menu.c.
# (array name, C condition or None, row size in the English build,
#  [(row condition or None, text)]).  \n = line break.
# ---------------------------------------------------------------------------
SUBMENUS = [
    ("gSubMenu_TXP", None, 13, [(None, "自定\nUSER"), (None, "低一\nLOW 1"), (None, "低二\nLOW 2"), (None, "低三\nLOW 3"), (None, "低四\nLOW 4"), (None, "低五\nLOW 5"), (None, "中\nMID"), (None, "高\nHIGH")]),
    ("gSubMenu_SFT_D", None, 4, [(None, "关"), (None, "+"), (None, "-")]),
    ("gSubMenu_W_N", None, 10, [(None, "宽带\nWIDE"), (None, "窄带\nNAR")]),
    ("gSubMenu_OFF_ON", None, 4, [(None, "关"), (None, "开")]),
    ("gSubMenu_RXMode", None, 16, [(None, "仅主频"), (None, "双收响应"), (None, "跨频段"), (None, "双收主发"),
                                   ("ENABLE_FEAT_F4HWN_FULL_WATCH", "全收响应"),
                                   ("ENABLE_FEAT_F4HWN_FULL_WATCH", "主发全收")]),
    ("gSubMenu_MDF", None, 15, [(None, "信道频率"), (None, "信道编号"), (None, "信道名称"), (None, "名称加频率")]),
    ("gSubMenu_PTT_ID", None, 15, [(None, "关"), (None, "上线码"), (None, "下线码"), (None, "上下线码"),
                                   (None, "阿波罗\n昆达")]),
    ("gSubMenu_PONMSG", None, 8, [("ENABLE_FEAT_F4HWN", "全部"), ("ENABLE_FEAT_F4HWN", "声音"),
                                  ("!ENABLE_FEAT_F4HWN", "全部"), (None, "信息"), (None, "电压"),
                                  ("ENABLE_FEAT_F4HWN_LOGO", "标志"), (None, "无")]),
    ("gSubMenu_ROGER", None, 9, [(None, "关"), (None, "摩托蛙鸣"), (None, "MDC-1200")]),   # row 9 (English: 6): menu.h declares it per build
    ("gSubMenu_RESET", None, 6, [(None, "VFO"), (None, "全部")]),   # row 6 (English: 4): menu.h declares it per build
    ("gSubMenu_F_LOCK", None, 25, [(None, "默认扩展\n137-174\n400-470"), (None, "美规业余\n144-148\n420-450"),
                                   ("ENABLE_FEAT_F4HWN_CA", "加规业余\n144-148\n430-450"),
                                   (None, "欧规业余\n144-146\n430-440"), (None, "英规业余\n144-148\n430-440"),
                                   (None, "137-174\n400-430"), (None, "137-174\n400-438"),
                                   ("ENABLE_FEAT_F4HWN_PMR", "PMR 446"),
                                   ("ENABLE_FEAT_F4HWN_GMRS_FRS_MURS", "GMRS\nFRS\nMURS"),
                                   (None, "全禁用"), (None, "全解锁")]),
    ("gSubMenu_RX_TX", None, 6, [(None, "关"), (None, "发"), (None, "收"), (None, "发/收")]),
    ("gSubMenu_BAT_TXT", None, 8, [(None, "无"), (None, "电压"), (None, "百分比")]),
    ("gSubMenu_BATTYP", None, 11, [(None, "1600mAh K5"), (None, "2200mAh K5"), (None, "3500mAh K5"),
                                   (None, "1400mAh K1"), (None, "2500mAh K1")]),
    ("gSubMenu_SET_NAV", None, 17, [(None, "左右键\nUV-K1"), (None, "上下键\nUV-K5(8)")]),
    ("gSubMenu_SET_PWR", "ENABLE_FEAT_F4HWN", 6, [(None, "< 20m"), (None, "125m"), (None, "250m"), (None, "500m"),
                                                  (None, "1"), (None, "2"), (None, "5")]),
    ("gSubMenu_SET_PTT", "ENABLE_FEAT_F4HWN", 8, [(None, "点动"), (None, "保持")]),
    ("gSubMenu_SET_TOT", "ENABLE_FEAT_F4HWN", 7, [(None, "关"), (None, "声音"), (None, "视觉"), (None, "全部")]),
    ("gSubMenu_SET_LCK", "ENABLE_FEAT_F4HWN", 17, [(None, "键盘"), (None, "键盘\n侧键"), (None, "键盘\n发射键"),
                                                   (None, "键盘\n侧键\n发射键")]),
    ("gSubMenu_SET_MET", "ENABLE_FEAT_F4HWN", 8, [(None, "微小"), (None, "经典")]),
    ("gSubMenu_SET_SCN", "ENABLE_FEAT_F4HWN_SCAN_FASTER", 7, [(None, "正常"), (None, "快速")]),
    ("gSubMenu_SET_AUD_FM", "ENABLE_FEAT_F4HWN_AUDIO", 11, [(None, "平坦\nFLAT"), (None, "干净\nCLEAN"), (None, "中等\nMID"), (None, "增强\nBOOST"), (None, "最大\nMAX")]),
    ("gSubMenu_SET_AUD_AM", "ENABLE_FEAT_F4HWN_AUDIO", 11, [(None, "尖锐\nSHARP"), (None, "原味\nSTOCK"), (None, "开放\nOPEN")]),
    ("gSubMenu_SET_NFM", "ENABLE_FEAT_F4HWN_NARROWER", 12, [(None, "窄带\nNAR"), (None, "超窄带\nNAR+")]),
    ("gSubMenu_SET_KEY", "ENABLE_FEAT_F4HWN_RESCUE_OPS", 9, [(None, "菜单键"), (None, "上键"), (None, "下键"),
                                                             (None, "退出键"), (None, "星号键")]),
    ("gSubMenu_SET_SAV", "ENABLE_FEAT_F4HWN && ENABLE_FEAT_F4HWN_LOGO_SAV", 7,
     [(None, "关"), (None, "标志"), (None, "标志+"), (None, "矩阵")]),
]

# side-key action names (row size 14): ACTION_OPT_* -> Chinese
ACTIONS = {
    "ACTION_OPT_NONE": "无", "ACTION_OPT_FLASHLIGHT": "手电筒", "ACTION_OPT_POWER": "调功率",
    "ACTION_OPT_MONITOR": "监听", "ACTION_OPT_SCAN": "扫描", "ACTION_OPT_VOX": "声控发射",
    "ACTION_OPT_FM": "收音机", "ACTION_OPT_1750": "1750Hz", "ACTION_OPT_KEYLOCK": "键盘锁",
    "ACTION_OPT_A_B": "A/B切换", "ACTION_OPT_VFO_MR": "VFO/信道", "ACTION_OPT_SWITCH_DEMODUL": "解调模式",
    "ACTION_OPT_RXMODE": "守候模式", "ACTION_OPT_MAINONLY": "单通道", "ACTION_OPT_PTT": "发射键方式",
    "ACTION_OPT_WN": "宽窄带", "ACTION_OPT_MUTE": "静音", "ACTION_OPT_RXA": "音色",
    "ACTION_OPT_RXTX_LOG": "射频日志", "ACTION_OPT_BEAM": "BEAM", "ACTION_OPT_POWER_HIGH": "一键\n高功率",
    "ACTION_OPT_REMOVE_OFFSET": "取消频差", "ACTION_OPT_FOXHUNT": "猎狐", "ACTION_OPT_BEACON": "信标",
    "ACTION_OPT_TONECALL": "呼叫音", "ACTION_OPT_APP_LIST": "应用列表", "ACTION_OPT_APP_SPECTRUM3D": "三维频谱",
    "ACTION_OPT_APP_OPEN_1": "打开应用1", "ACTION_OPT_APP_OPEN_2": "打开应用2", "ACTION_OPT_APP_OPEN_3": "打开应用3",
    "ACTION_OPT_APP_OPEN_4": "打开应用4", "ACTION_OPT_APP_OPEN_5": "打开应用5",
}
ACTION_ROW = 14

# ---------------------------------------------------------------------------
# UI_LoadText() table (ui/helper.c, rows of UI_TEXT_SIZE = 17 bytes).
# enum -> (English, Chinese).  English == Chinese means "keep English": drawn with the 3x5
# font (GUI_DisplaySmallest*), which has no Chinese glyphs.
# ---------------------------------------------------------------------------
UI_TEXTS = [
    ("UI_TEXT_VFO_NORMAL", "", ""),
    ("UI_TEXT_VFO_BUSY", "BUSY", "繁忙"),
    ("UI_TEXT_VFO_BAT_LOW", "BAT LOW", "电量低"),
    ("UI_TEXT_VFO_TX_DISABLE", "TX DISABLE", "禁止发射"),
    ("UI_TEXT_VFO_TIMEOUT", "TIMEOUT", "发射超时"),
    ("UI_TEXT_VFO_VOLT_HIGH", "VOLT HIGH", "电压过高"),
    ("UI_TEXT_LOW_BATTERY", "LOW BATTERY", "电池电量低"),
    ("UI_TEXT_SCAN_LIST", "SCAN LIST ", "扫描列表 "),
    ("UI_TEXT_TRIPLE_WATCH", "TRIPLE WATCH", "TRIPLE WATCH"),   # 3x5 font
    ("UI_TEXT_QUAD_WATCH", "QUAD WATCH", "QUAD WATCH"),         # 3x5 font
    ("UI_TEXT_UNLOCK_KEYBOARD", "UNLOCK KEYBOARD", "解锁键盘"),
    ("UI_TEXT_SCANNER_SAVE_PROMPT", "Save?", "保存?"),
    ("UI_TEXT_SCANNER_SAVE_PREFIX", "Save:", "保存:"),           # 5 bytes: scanner.c appends at +5
    ("UI_TEXT_SCANNER_SEARCH_FREQ", "Search Freq", "搜索频率"),
    ("UI_TEXT_SCANNER_SEARCH_TONE", "Search Tone", "搜索亚音"),
    ("UI_TEXT_SCANNER_COMPLETE", "Scan Complete", "扫描完成"),
    ("UI_TEXT_SCANNER_FAILED", "Scan Failed", "扫描失败"),
    ("UI_TEXT_SCANNER_FREQ_UNKNOWN", "Freq:---.-----", "频率:---.-----"),
    ("UI_TEXT_SCANNER_TONE_UNKNOWN", "Tone:---", "亚音:---"),
    ("UI_TEXT_SCANNER_TONE_NONE", "Tone:None", "亚音:无"),
    ("UI_TEXT_APP_TITLE", "F4HWN APPS", "F4HWN APPS"),             # 3x5 font
    ("UI_TEXT_APP_ERROR", "APP ERROR", "APP ERROR"),               # 3x5 font
    ("UI_TEXT_PRESS_ANY_KEY", "Press any key", "按任意键"),
    ("UI_TEXT_NO_APPS", "NO APPS", "无应用"),
    ("UI_TEXT_BAD_SLOT", "BAD SLOT", "槽位错误"),
    ("UI_TEXT_NO_APP", "NO APP", "无此应用"),
    ("UI_TEXT_UPDATE_APP", "UPDATE APP", "请更新应用"),
    ("UI_TEXT_UPDATE_FIRMWARE", "UPDATE FIRMWARE", "请更新固件"),
    ("UI_TEXT_REINSTALL_APP", "REINSTALL APP", "请重装应用"),
    ("UI_TEXT_AUTH", "AUTH", "认证失败"),
    ("UI_TEXT_NOT_SUPPORTED", "NOT SUPPORTED", "不支持"),
    ("UI_TEXT_ERROR", "ERROR", "错误"),
]
UI_TEXT_ROW = 17

# Hard-coded strings at single places: ZH_<name>, used as UI_STR("english", ZH_<name>).
# Safety-critical texts (multiboot "DO NOT POWER OFF", config errors) are NOT translated on purpose:
# they must stay readable when the Chinese font data is missing.
LITERALS = {
    "TXLOCK_PLAN": "按方案锁频\n详见锁频项",
    "READ_MANUAL": "阅读\n说明书",
    "ITEMS": "个项目",
    "NONE": "无", "STOP": "停止", "MIX": "混合\nMIX", "ALL": "全部\nALL", "OFF": "关", "ON": "开",
    "PRESS_EXIT": "按退出键",
    "SCNRNG": "扫范围",
    "PASSWORD": "密码", "RELEASE": "请松开", "ALL_KEYS": "所有按键",
    # AirCopy screen (Service edition, ui/aircopy.c): big font, 2..127 = 126 columns, 7 characters
    "AC_FLASH": "闪存拷贝", "AC_CABLE": "线缆拷频", "AC_AIR": "空中拷频", "AC_AIR_RDY": "空中拷频(就绪)",
    "AC_FLASH_REBOOT": "闪存重启",
    "AC_FLASH_OK": "闪存拷贝完成", "AC_CABLE_OK": "线缆拷频完成", "AC_AIR_OK": "空中拷频完成",
    "AC_FLASH_FAIL": "闪存拷贝失败", "AC_CABLE_FAIL": "线缆拷频失败", "AC_AIR_FAIL": "空中拷频失败",
    "AC_MEM_FMT": "信道%03u-%03u", "AC_SETTINGS": "设置", "AC_FLASH2M": "闪存 2M", "AC_ALL": "全部(信道+设置)",
    "SCAN_FREQ_FMT": "频率:%u.%05u",
    "SCAN_CTCSS_FMT": "亚音:%u.%uHz",
}
# (max columns in the big font / small font where known) -> checked as plain width
LITERAL_WIDTH = {"SCNRNG": 48, "AC_AIR_RDY": 126, "AC_ALL": 126, "PASSWORD": 128, "RELEASE": 128, "ALL_KEYS": 128, "PRESS_EXIT": 109}


def cstr(s):
    out = ""
    for b in s.encode('gb2312'):
        if b == 10:
            out += "\\n"
        elif 32 <= b < 127 and chr(b) not in '"\\?':
            out += chr(b)
        else:
            out += "\\%03o" % b
    return '"%s"' % out


def width(s, hanzi, ascii_):
    return sum(hanzi if ord(c) > 127 else ascii_ for c in s)


def check(where, text, row):
    """row size, line count and line width of one option text"""
    bad = 0
    n = len(text.encode('gb2312')) + 1
    if n > row:
        print("DOES NOT FIT row %d: %s %r needs %d" % (row, where, text, n)); bad = 1
    lines = text.split("\n")
    if len(lines) > 3:
        print("MORE THAN 3 LINES (switches to small font): %s %r" % (where, text)); bad = 1
    for ln in lines:
        if width(ln, 16, 8) > 80:
            print("LINE TOO WIDE (%d columns): %s %r" % (width(ln, 16, 8), where, ln)); bad = 1
    return bad


def main():
    deffile, outfile = sys.argv[1:3]
    entries = re.findall(r'MENU_ITEM\(\s*"([^"]*)"\s*,\s*(\w+)\s*\)', open(deffile, encoding='utf-8').read())
    ids = {}
    problems = 0
    for eng, mid in entries:
        if eng not in ITEMS:
            print("MISSING translation:", eng, mid); problems += 1; continue
        zh = ITEMS[eng]
        if len(zh) == 2 and all(ord(c) > 127 for c in zh):
            # a two-character name is padded to the width of three: two ASCII spaces (16 columns)
            # between the characters, like the 6.3.0 CN release ("背  光")
            zh = zh[0] + "  " + zh[1]
        if len(zh.encode('gb2312')) > 6:
            print("TOO LONG (>6 bytes):", eng, zh); problems += 1
        if width(zh, 16, 8) > 48:
            print("TOO WIDE (>48 columns):", eng, zh, width(zh, 16, 8)); problems += 1
        if mid in ids:
            if ids[mid][1] != zh:   # same id under two configurations: the F4HWN one comes first
                print("note: id %s has two names, keeping %s (%s), ignoring %s (%s)" % (mid, ids[mid][1], ids[mid][0], zh, eng))
            continue
        ids[mid] = (eng, zh)
    for cat, zh in CATEGORIES.items():
        if len(zh.encode('gb2312')) > 8:
            print("CATEGORY TOO LONG:", cat, zh); problems += 1
    for act, zh in ACTIONS.items():
        problems += check("action " + act, zh, ACTION_ROW)

    sub = ["/* GENERATED by tools/cnfont/gen_menu_zh.py - do not edit.",
           " * Chinese sub-menu option arrays (replace the English ones in ui/menu.c). */", "",
           "#ifndef ENABLE_FEAT_F4HWN", '#error "ENABLE_FEAT_F4HWN_CN needs ENABLE_FEAT_F4HWN"', "#endif",
           "#ifdef ENABLE_VOICE", '#error "ENABLE_FEAT_F4HWN_CN does not support ENABLE_VOICE"', "#endif", "",
           'const char* gSubMenu_NA = "N/A";', ""]
    for name, cond, row, rows in SUBMENUS:
        for _, text in rows:
            problems += check(name, text, row)
        if cond:
            sub.append("#if " + " && ".join("defined(%s)" % c for c in cond.split(" && ")))
        sub.append("const char %s[][%d] FW_ASSET =\n{" % (name, row))
        for rcond, text in rows:
            if rcond:
                sub.append("#if " + ("!defined(%s)" % rcond[1:] if rcond[0] == "!" else "defined(%s)" % rcond))
            sub.append("    %s," % cstr(text))
            if rcond:
                sub.append("#endif")
        sub.append("};")
        if cond:
            sub.append("#endif")
        sub.append("")
    if problems:
        sys.exit(1)

    lines = ["/* GENERATED by tools/cnfont/gen_menu_zh.py - do not edit.",
             " * Chinese menu names as GB2312 octal escapes; ZH_<menu id> / ZH_<category> / ZH_<action>. */", ""]
    for mid, (eng, zh) in ids.items():
        lines.append("#define ZH_%-20s %-24s /* %s */" % (mid, cstr(zh), eng or "(end)"))
    lines.append("")
    for cat, zh in CATEGORIES.items():
        lines.append("#define ZH_%-20s %s" % (cat, cstr(zh)))
    lines.append("")
    for act, zh in ACTIONS.items():
        lines.append("#define ZH_%-28s %s" % (act, cstr(zh)))
    # UI_LoadText table + literal macros
    ut = ["/* GENERATED by tools/cnfont/gen_menu_zh.py - do not edit. Included by ui/helper.c only. */", "",
          "static const char gUiText[UI_TEXT_COUNT][UI_TEXT_SIZE] FW_ASSET = {"]
    for enum, en, zh in UI_TEXTS:
        n = len(zh.encode('gb2312')) + 1
        if n > UI_TEXT_ROW:
            print("UI TEXT TOO LONG:", enum, zh, n); problems += 1
        if zh != en and width(zh, 16, 8) > 128:
            print("UI TEXT TOO WIDE:", enum, zh); problems += 1
        ut.append("    [%s] = %s," % (enum, cstr(zh)))
    ut.append("};")
    lit = ["/* GENERATED by tools/cnfont/gen_menu_zh.py - do not edit. Included through ui/helper.h. */", ""]
    for name, zh in LITERALS.items():
        for ln in zh.split("\n"):
            lim = LITERAL_WIDTH.get(name, 128)
            if "%" not in ln and width(ln, 16, 8) > lim:
                print("LITERAL TOO WIDE:", name, ln, width(ln, 16, 8), ">", lim); problems += 1
        lit.append("#define ZH_%-16s %s" % (name, cstr(zh)))
    if problems:
        sys.exit(1)
    open(outfile.replace("menu_zh.h", "ui_texttab_zh.h"), 'w', encoding='ascii').write("\n".join(ut) + "\n")
    open(outfile.replace("menu_zh.h", "ui_text_zh.h"), 'w', encoding='ascii').write("\n".join(lit) + "\n")
    open(outfile, 'w', encoding='ascii').write("\n".join(lines) + "\n")
    open(outfile.replace("menu_zh.h", "menu_sub_zh.h"), 'w', encoding='ascii').write("\n".join(sub) + "\n")
    print("%d menu ids, %d categories, %d option arrays, %d side-key names" %
          (len(ids), len(CATEGORIES), len(SUBMENUS), len(ACTIONS)))


if __name__ == "__main__":
    main()
