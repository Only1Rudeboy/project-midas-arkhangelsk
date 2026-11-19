German text (translation v2) - generator for port/src/port_lang_de.c
=====================================================================
v10_extract.json   frozen baseline: EN (assets/obseg/text/*E.c) + v10 German
                   + port string pairs (g_LangTr). Do NOT re-extract it from a
                   v2 port_lang_de.c, the rules would be applied twice.
de_v2_ovr.py       the hand-written v2 German ("Bank.index" -> text), port
                   string additions (TR_OVR) and the film-quote list (QUOTES).
gen_de_v2.py       normalises terms, applies the overrides, re-derives the
                   lower-case watch copies, indents/wraps subtitles, checks
                   Latin-1, line widths (Jost advance widths), the 100/150
                   byte HUD buffers, and writes the C file.
setup_text_use.json  which ids the setups print via text_print_top/bottom
                   (made by scan_setup_text.py from assets/obseg/setup).

Regenerate (needs python3 + fontTools and Jost.ttf, OFL, Google Fonts):
  JOST_TTF=/path/Jost.ttf python3 port/tools/lang_de/gen_de_v2.py port/src/port_lang_de.c
  -> check_report.txt next to the script lists every problem (must be 0).
Characters: Latin-1 only (font10 codes 0x21-0x7E, 0xA1-0xFF). Quotes are
written as »...« (German typesetting, Latin-1) - „ " are not in the font.
