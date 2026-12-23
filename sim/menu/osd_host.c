#include "../../fw/osd.c"
int printf(const char *, ...);
void osd_dump(void)
{
	static const char st[] = " T>fW.";
	printf("+%s--------------------------------+\n", visible ? "-" : "(hidden)");
	for (int l = 0; l < OSD_LINES; l++) {
		printf("%c|", st[line_style[l]]);
		for (int c = 0; c < OSD_COLS; c++) { unsigned char ch = txt[l][c]; printf("%c", ch == 0x1e ? '<' : ch == 0x1f ? '>' : ch < 32 ? (ch ? '*' : ' ') : ch > 126 ? '#' : ch); }
		printf("|%s\n", (rules >> l) & 1 ? "_" : "");
	}
}
