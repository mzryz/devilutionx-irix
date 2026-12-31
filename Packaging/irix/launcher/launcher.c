/* devilutionx-launcher: chooses the game and its settings, then starts DevilutionX.
   For IRIX 6.5 with Motif 1.2.

   The settings are those of the game itself, in diablo.ini next to the saved
   games: they are read when the launcher starts and after every game, and only
   lines that were changed here are changed there. The launcher's own files
   ("settings" with the folder of the game files, and the log) are in
   ~/.devilutionx-launcher.

   "devilutionx-launcher.defaults" next to this program can give other first
   values, in the same form as "settings", plus program=FILE (DevilutionX
   itself), saves=FOLDER (saved games and diablo.ini) and cores=1 to keep memory
   dumps of crashes. */
#include "SDL_x11sgivc.h"

#include <X11/Shell.h>
#include <Xm/FileSB.h>
#include <Xm/Form.h>
#include <Xm/Frame.h>
#include <Xm/Label.h>
#include <Xm/MessageB.h>
#include <Xm/PushB.h>
#include <Xm/RowColumn.h>
#include <Xm/Scale.h>
#include <Xm/Separator.h>
#include <Xm/Text.h>
#include <Xm/ToggleB.h>
#include <Xm/Xm.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define PATHLEN 1024
#define VOLUME_MIN (-1600)

/* the games that can be in the folder */
enum { DIABLO, HELLFIRE, SHAREWARE, GAMES };
static struct {
	const char *id, *title, *flag, *needs;
	int there;
	Widget toggle;
} games[GAMES] = {
	{ "diablo", "Diablo", "--diablo", "diabdat.mpq" },
	{ "hellfire", "Hellfire", "--hellfire", "hellfire.mpq, hfmonk.mpq, hfmusic.mpq, hfvoice.mpq" },
	{ "shareware", "Shareware", "--spawn", "spawn.mpq" }
};

/* what is set in diablo.ini */
enum { SCALE, WIDTH, HEIGHT, QUALITY, FULLSCREEN, WHOLE, LIMIT, FPS, INTRO, HFINTRO,
	SOUND, MUSIC, RATE, RUN, XPBAR, HEALTHBAR, GOLD, NUMSET };
static const struct {
	const char *section, *key;
	int first; /* the game's own first value */
} inikey[NUMSET] = {
	{ "Graphics", "Upscale", 1 },
	{ "Graphics", "Width", 640 },
	{ "Graphics", "Height", 480 },
	{ "Graphics", "Scaling Quality", 2 },
	{ "Graphics", "Fullscreen", 1 },
	{ "Graphics", "Integer Scaling", 0 },
	{ "Graphics", "Frame Rate Control", 2 },
	{ "Graphics", "Show FPS", 0 },
	{ "StartUp", "Diablo Intro", 1 },
	{ "StartUp", "Hellfire Intro", 1 },
	{ "Audio", "Sound Volume", 0 },
	{ "Audio", "Music Volume", 0 },
	{ "Audio", "Sample Rate", 22050 },
	{ "Game", "Run in Town", 0 },
	{ "Game", "Experience Bar", 0 },
	{ "Game", "Enemy Health Bar", 0 },
	{ "Game", "Auto Gold Pickup", 0 }
};
static int set[NUMSET];

static int cur = -1, advanced, haveGL, cores;
static char home[PATHLEN], dir[PATHLEN], exedir[PATHLEN], program[PATHLEN];
static char folder[PATHLEN], saves[PATHLEN];

static XtAppContext app;
static Display* dpy;
static Widget top, status, folderL, playB, advB, advFrame, advBelow, buttons;
static Widget scaleM, resM, qualityM, qualityL, limitM, rateM, soundS, musicS;
static Widget ticks[NUMSET];
static pid_t child;

typedef struct {
	int w, h;
} Res;
static Res sizes[64];
static int numsizes;

/* ---------- small helpers ---------- */

static void join(char* to, const char* a, const char* b)
{
	snprintf(to, PATHLEN, "%s/%s", a, b);
}

static int isfile(const char* p)
{
	struct stat s;
	return stat(p, &s) == 0 && S_ISREG(s.st_mode);
}

static char* trim(char* s)
{
	char* e;
	while (isspace((unsigned char) *s)) s++;
	e = s + strlen(s);
	while (e > s && isspace((unsigned char) e[-1])) *--e = 0;
	return s;
}

static XmString str(const char* s)
{
	return XmStringCreateLtoR((char*) s, XmSTRING_DEFAULT_CHARSET);
}

static void setlabel(Widget w, const char* s)
{
	XmString x = str(s);
	XtVaSetValues(w, XmNlabelString, x, NULL);
	XmStringFree(x);
}

static void say(const char* fmt, ...)
{
	char b[PATHLEN + 200];
	va_list a;
	va_start(a, fmt);
	vsnprintf(b, sizeof b, fmt, a);
	va_end(a);
	setlabel(status, b);
}

static int isdir(const char* p)
{
	struct stat s;
	return stat(p, &s) == 0 && S_ISDIR(s.st_mode);
}

/* ---------- the game files ---------- */

/* DevilutionX looks for these names in small letters, for the first one also in capitals */
static int has(const char* where, const char* name)
{
	char p[PATHLEN];
	join(p, where, name);
	return access(p, R_OK) == 0 && isfile(p);
}

/* Notes which games are in a folder; returns how many */
static int look(const char* where)
{
	int n = 0, i;
	for (i = 0; i < GAMES; i++) games[i].there = 0;
	if (where[0]) {
		games[DIABLO].there = has(where, "diabdat.mpq") || has(where, "DIABDAT.MPQ");
		games[HELLFIRE].there = games[DIABLO].there && has(where, "hellfire.mpq") && has(where, "hfmonk.mpq") && has(where, "hfmusic.mpq") && has(where, "hfvoice.mpq");
		games[SHAREWARE].there = has(where, "spawn.mpq");
	}
	for (i = 0; i < GAMES; i++) n += games[i].there;
	return n;
}

static void pickgame(void)
{
	int i;
	if (cur >= 0 && games[cur].there) return;
	for (cur = -1, i = 0; cur < 0 && i < GAMES; i++)
		if (games[i].there) cur = i;
}

/* ---------- diablo.ini ---------- */

static char** lines;
static int numlines;

static void readini(void)
{
	char p[PATHLEN], b[4096];
	FILE* f;
	while (numlines > 0) free(lines[--numlines]);
	join(p, saves, "diablo.ini");
	if (!(f = fopen(p, "r"))) return;
	while (fgets(b, sizeof b, f)) {
		b[strcspn(b, "\r\n")] = 0;
		lines = realloc(lines, (numlines + 1) * sizeof *lines);
		lines[numlines++] = strdup(b);
	}
	fclose(f);
}

/* The number of the line with this key, or -1; then *at is where it can be added, -1 if there is no such section */
static int findkey(const char* section, const char* key, int* at)
{
	int i, in = 0;
	size_t n = strlen(section), k = strlen(key);
	*at = -1;
	for (i = 0; i < numlines; i++) {
		const char* s = lines[i];
		while (isspace((unsigned char) *s)) s++;
		if (*s == '[') {
			in = strncasecmp(s + 1, section, n) == 0 && s[n + 1] == ']';
			if (in && *at < 0) *at = i + 1;
		} else if (in && strncasecmp(s, key, k) == 0) {
			s += k;
			while (isspace((unsigned char) *s)) s++;
			if (*s == '=') return i;
		}
	}
	return -1;
}

static int getini(int what)
{
	int at, i = findkey(inikey[what].section, inikey[what].key, &at);
	const char* v;
	if (i < 0) return inikey[what].first;
	v = strchr(lines[i], '=') + 1;
	while (isspace((unsigned char) *v)) v++;
	if (!strncasecmp(v, "true", 4) || !strncasecmp(v, "yes", 3) || !strncasecmp(v, "on", 2)) return 1;
	return isdigit((unsigned char) *v) || *v == '-' ? atoi(v) : 0;
}

static void addline(int at, const char* s)
{
	lines = realloc(lines, (numlines + 1) * sizeof *lines);
	memmove(lines + at + 1, lines + at, (numlines - at) * sizeof *lines);
	lines[at] = strdup(s);
	numlines++;
}

/* Puts what is different into the file; returns 0 if that fails */
static int writeini(void)
{
	char p[PATHLEN], tmp[PATHLEN + 8], b[200];
	int i, at, k, bad, differs = 0;
	FILE* f;

	/* the game may have changed it since */
	readini();
	for (i = 0; i < NUMSET; i++) {
		if (getini(i) == set[i]) continue;
		differs = 1;
		sprintf(b, "%s=%d", inikey[i].key, set[i]);
		k = findkey(inikey[i].section, inikey[i].key, &at);
		if (k >= 0) {
			free(lines[k]);
			lines[k] = strdup(b);
			continue;
		}
		if (at < 0) {
			char s[60];
			sprintf(s, "[%s]", inikey[i].section);
			addline(numlines, s);
			at = numlines;
		}
		addline(at, b);
	}
	if (!differs) return 1;
	join(p, saves, "diablo.ini");
	snprintf(tmp, sizeof tmp, "%s.new", p);
	if (!(f = fopen(tmp, "w"))) {
		say("Cannot write %s: %s", tmp, strerror(errno));
		return 0;
	}
	for (i = 0; i < numlines; i++) fprintf(f, "%s\n", lines[i]);
	bad = ferror(f);
	if (fclose(f) || bad || rename(tmp, p)) {
		say("Cannot write %s: %s", p, strerror(errno));
		unlink(tmp);
		return 0;
	}
	return 1;
}

static void takeini(void)
{
	int i;
	readini();
	for (i = 0; i < NUMSET; i++) set[i] = getini(i);
}

/* ---------- the launcher's own settings ---------- */

static void load(const char* path)
{
	char line[PATHLEN + 100], *k, *v;
	FILE* f = fopen(path, "r");
	int i;

	if (!f) return;
	while (fgets(line, sizeof line, f)) {
		if (line[0] == '#' || !(v = strchr(line, '='))) continue;
		*v++ = 0;
		k = trim(line);
		v = trim(v);
		if (!strcmp(k, "folder")) snprintf(folder, PATHLEN, "%s", v);
		else if (!strcmp(k, "program")) snprintf(program, PATHLEN, "%s", v);
		else if (!strcmp(k, "saves")) snprintf(saves, PATHLEN, "%s", v);
		else if (!strcmp(k, "advanced")) advanced = atoi(v);
		else if (!strcmp(k, "cores")) cores = atoi(v);
		else if (!strcmp(k, "game")) {
			for (i = 0; i < GAMES; i++)
				if (!strcmp(v, games[i].id)) cur = i;
		}
	}
	fclose(f);
}

static int save(void)
{
	char path[PATHLEN], tmp[PATHLEN];
	FILE* f;
	int bad;

	join(path, dir, "settings");
	join(tmp, dir, "settings.new");
	if (!(f = fopen(tmp, "w"))) {
		say("Cannot write %s: %s", tmp, strerror(errno));
		return 0;
	}
	fprintf(f, "# written by devilutionx-launcher\nfolder=%s\nadvanced=%d\n", folder, advanced);
	if (cur >= 0) fprintf(f, "game=%s\n", games[cur].id);
	bad = ferror(f);
	if (fclose(f) || bad || rename(tmp, path)) {
		say("Cannot write %s: %s", path, strerror(errno));
		return 0;
	}
	return writeini();
}

static void findsizes(void)
{
	static const Res usual[] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 1024 }, { 1600, 1200 } };
	int s = DefaultScreen(dpy), W = DisplayWidth(dpy, s), H = DisplayHeight(dpy, s), i, j, n = 0;
	const SGIVC_Format* f = SGIVC_Check(dpy, s) ? SGIVC_List(dpy, s, &n) : NULL;

	if (!f) n = XtNumber(usual);
	for (i = 0; i < n && numsizes < 60; i++) {
		int w = f ? f[i].width : usual[i].w, h = f ? f[i].height : usual[i].h;
		/* nothing larger than the desktop can be shown */
		if (w < 640 || h < 480 || w > W || h > H || w > 2 * h || (f && f[i].fields > 1)) continue;
		for (j = 0; j < numsizes; j++)
			if (sizes[j].w == w && sizes[j].h == h) break;
		if (j < numsizes) continue;
		for (j = numsizes++; j > 0 && (sizes[j - 1].w > w || (sizes[j - 1].w == w && sizes[j - 1].h > h)); j--)
			sizes[j] = sizes[j - 1];
		sizes[j].w = w;
		sizes[j].h = h;
	}
	if (!numsizes) sizes[numsizes++] = usual[0];
}

static void addsize(int w, int h)
{
	int j;
	for (j = 0; j < numsizes; j++)
		if (sizes[j].w == w && sizes[j].h == h) return;
	if (numsizes >= 64) return;
	for (j = numsizes++; j > 0 && (sizes[j - 1].w > w || (sizes[j - 1].w == w && sizes[j - 1].h > h)); j--)
		sizes[j] = sizes[j - 1];
	sizes[j].w = w;
	sizes[j].h = h;
}

/* ---------- the window ---------- */

/* Chooses the entry with this value; the first one that can be used if there is none */
static int choose(Widget menu, int value)
{
	Widget pull, *kids, pick = NULL;
	Cardinal n, i;
	XtPointer v;
	Boolean on;

	XtVaGetValues(menu, XmNsubMenuId, &pull, NULL);
	XtVaGetValues(pull, XmNchildren, &kids, XmNnumChildren, &n, NULL);
	for (i = 0; i < n; i++) {
		XtVaGetValues(kids[i], XmNuserData, &v, XmNsensitive, &on, NULL);
		if (!on) continue;
		if (!pick || (int) (long) v == value) pick = kids[i];
		if ((int) (long) v == value) break;
	}
	if (!pick) return value;
	XtVaSetValues(menu, XmNmenuHistory, pick, NULL);
	XtVaGetValues(pick, XmNuserData, &v, NULL);
	return (int) (long) v;
}

static void shorten(char* to, const char* p)
{
	char b[PATHLEN];
	size_t n = strlen(home);
	if (n > 1 && strncmp(p, home, n) == 0 && (p[n] == '/' || !p[n]))
		snprintf(b, sizeof b, "~%s", p + n);
	else
		snprintf(b, sizeof b, "%s", p);
	n = strlen(b);
	if (n > 44)
		sprintf(to, "...%s", b + n - 41);
	else
		strcpy(to, b);
}

static void on_volume(Widget w, XtPointer c, XtPointer x)
{
	int v = ((XmScaleCallbackStruct*) x)->value;
	set[(int) (long) c] = VOLUME_MIN - VOLUME_MIN * v / 100;
	say("%s", "");
}

static void setvolume(Widget w, int v)
{
	if (v < VOLUME_MIN) v = VOLUME_MIN;
	if (v > 0) v = 0;
	XmScaleSetValue(w, (100 * (v - VOLUME_MIN) - VOLUME_MIN / 2) / -VOLUME_MIN);
}

static void show(void)
{
	char b[100];
	int i, n;

	for (i = 0; i < GAMES; i++) {
		XmToggleButtonSetState(games[i].toggle, i == cur, False);
		XtSetSensitive(games[i].toggle, games[i].there);
	}
	if (cur >= 0)
		shorten(b, folder);
	else
		strcpy(b, folder[0] ? "no game files there - choose the folder" : "choose the folder");
	setlabel(folderL, b);
	XtSetSensitive(playB, cur >= 0);

	if (!haveGL) set[SCALE] = 0;
	/* "bilinear" and "anisotropic" are the same here */
	choose(scaleM, set[SCALE] != 0);
	choose(qualityM, set[QUALITY] != 0);
	n = choose(resM, set[WIDTH] * 10000 + set[HEIGHT]);
	set[WIDTH] = n / 10000;
	set[HEIGHT] = n % 10000;
	choose(limitM, set[LIMIT] != 0 ? 2 : 0);
	choose(rateM, set[RATE]);
	for (i = 0; i < NUMSET; i++)
		if (ticks[i]) XmToggleButtonSetState(ticks[i], set[i] != 0, False);
	XtSetSensitive(qualityM, set[SCALE] != 0);
	XtSetSensitive(qualityL, set[SCALE] != 0);
	XtSetSensitive(ticks[WHOLE], set[SCALE] != 0);
	setvolume(soundS, set[SOUND]);
	setvolume(musicS, set[MUSIC]);
}

static void on_game(Widget w, XtPointer c, XtPointer x)
{
	cur = (int) (long) c;
	say("%s", "");
	show();
}

static void on_toggle(Widget w, XtPointer c, XtPointer x)
{
	int what = (int) (long) c, on = XmToggleButtonGetState(w) != 0;
	set[what] = on;
	if (what == INTRO) set[INTRO] = set[HFINTRO] = on ? 2 : 0; /* 1 is only once */
	say("%s", "");
}

static void on_option(Widget w, XtPointer c, XtPointer x)
{
	XtPointer v;
	int n, what = (int) (long) c;
	XtVaGetValues(w, XmNuserData, &v, NULL);
	n = (int) (long) v;
	if (what == WIDTH) {
		set[WIDTH] = n / 10000;
		set[HEIGHT] = n % 10000;
	} else
		set[what] = n;
	say("%s", "");
	show();
}

static void on_save(Widget w, XtPointer c, XtPointer x)
{
	if (save()) say("Settings saved.");
}

static void layout(void)
{
	XmString s;
	Widget form = XtParent(advFrame);
	Boolean on = XtIsManaged(form);
	/* otherwise the window keeps room for both arrangements */
	if (on) XtUnmanageChild(form);
	if (advanced) {
		XtManageChild(advFrame);
		XtVaSetValues(advBelow, XmNtopWidget, advFrame, NULL);
	} else {
		XtVaSetValues(advBelow, XmNtopWidget, advB, NULL);
		XtUnmanageChild(advFrame);
	}
	s = str(advanced ? "Advanced <<" : "Advanced >>");
	XtVaSetValues(advB, XmNlabelString, s, NULL);
	XmStringFree(s);
	if (on) XtManageChild(form);
	if (XtIsRealized(top)) {
		XtWidgetGeometry want;
		Dimension h;
		XtQueryGeometry(advFrame, NULL, &want);
		XtVaGetValues(top, XmNheight, &h, NULL);
		XtVaSetValues(top, XmNheight, (Dimension) (advanced ? h + want.height + 8 : h - want.height - 8), NULL);
	}
}

static void on_advanced(Widget w, XtPointer c, XtPointer x)
{
	advanced = !advanced;
	layout();
}

static void on_quit(Widget w, XtPointer c, XtPointer x)
{
	exit(0);
}

/* ---------- messages and the log ---------- */

static void gone(Widget w, XtPointer c, XtPointer x)
{
	XtDestroyWidget(XtParent(w)); /* the dialog's shell */
}

static void closelog(Widget w, XtPointer c, XtPointer x)
{
	XtDestroyWidget((Widget) c);
}

static void on_log(Widget w, XtPointer c, XtPointer x)
{
	char path[PATHLEN], *buf;
	Widget shell, form, text, b;
	const long most = 200000;
	long n, from = 0, i, o = 0;
	Arg a[12];
	int k = 0;
	FILE* f;

	join(path, dir, "log");
	if (!(f = fopen(path, "r"))) {
		say("There is no log yet.");
		return;
	}
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	if (n > most) {
		from = n - most;
		n = most;
	}
	buf = XtMalloc(n + 1);
	fseek(f, from, SEEK_SET);
	n = (long) fread(buf, 1, n, f);
	fclose(f);
	for (i = 0; i < n; i++) { /* nothing that a text window can't show */
		unsigned char ch = buf[i];
		if (ch == '\n' || ch == '\t' || (ch >= 32 && ch < 127)) buf[o++] = ch;
	}
	buf[o] = 0;

	shell = XtVaAppCreateShell("log", "DevilutionxLauncher", topLevelShellWidgetClass, dpy,
				   XmNtitle, "DevilutionX log", XmNiconName, "Diablo log", XmNdeleteResponse, XmDESTROY, NULL);
	form = XtVaCreateWidget("form", xmFormWidgetClass, shell, XmNhorizontalSpacing, 8, XmNverticalSpacing, 8, NULL);
	b = XtVaCreateManagedWidget("Close", xmPushButtonWidgetClass, form, XmNbottomAttachment, XmATTACH_FORM,
				    XmNrightAttachment, XmATTACH_FORM, NULL);
	XtAddCallback(b, XmNactivateCallback, closelog, (XtPointer) shell);
	XtSetArg(a[k], XmNeditMode, XmMULTI_LINE_EDIT);
	k++;
	XtSetArg(a[k], XmNeditable, False);
	k++;
	XtSetArg(a[k], XmNcursorPositionVisible, False);
	k++;
	XtSetArg(a[k], XmNrows, 28);
	k++;
	XtSetArg(a[k], XmNcolumns, 100);
	k++;
	text = XmCreateScrolledText(form, "text", a, k);
	XtVaSetValues(XtParent(text), XmNtopAttachment, XmATTACH_FORM, XmNleftAttachment, XmATTACH_FORM,
		      XmNrightAttachment, XmATTACH_FORM, XmNbottomAttachment, XmATTACH_WIDGET, XmNbottomWidget, b, NULL);
	XmTextSetString(text, buf);
	XtFree(buf);
	XtManageChild(text);
	XtManageChild(form);
	XtPopup(shell, XtGrabNone);
	XmTextShowPosition(text, XmTextGetLastPosition(text));
}

/* after the message has gone, or the main window would come up over the log */
static void logsoon(XtPointer c, XtIntervalId* id)
{
	on_log(NULL, NULL, NULL);
}

static void on_viewlog(Widget w, XtPointer c, XtPointer x)
{
	XtAppAddTimeOut(app, 400, logsoon, NULL);
}

static void message(const char* text, int withlog)
{
	Arg a[8];
	int k = 0;
	XmString m = str(text), t = str("DevilutionX"), l = str("View log"), c = str("Close");
	Widget d;

	XtSetArg(a[k], XmNmessageString, m);
	k++;
	XtSetArg(a[k], XmNdialogTitle, t);
	k++;
	XtSetArg(a[k], XmNdialogStyle, XmDIALOG_PRIMARY_APPLICATION_MODAL);
	k++;
	XtSetArg(a[k], XmNautoUnmanage, False);
	k++;
	if (withlog) {
		XtSetArg(a[k], XmNokLabelString, l);
		k++;
		XtSetArg(a[k], XmNcancelLabelString, c);
		k++;
	}
	d = XmCreateErrorDialog(top, "message", a, k);
	XtUnmanageChild(XmMessageBoxGetChild(d, XmDIALOG_HELP_BUTTON));
	if (withlog)
		XtAddCallback(d, XmNokCallback, on_viewlog, NULL);
	else
		XtUnmanageChild(XmMessageBoxGetChild(d, XmDIALOG_CANCEL_BUTTON));
	XtAddCallback(d, XmNokCallback, gone, NULL);
	XtAddCallback(d, XmNcancelCallback, gone, NULL);
	XmStringFree(m);
	XmStringFree(t);
	XmStringFree(l);
	XmStringFree(c);
	XtManageChild(d);
}

/* ---------- choosing the folder ---------- */

static void on_folder(Widget w, XtPointer c, XtPointer x)
{
	XmFileSelectionBoxCallbackStruct* s = (XmFileSelectionBoxCallbackStruct*) x;
	char path[PATHLEN], real[PATH_MAX], b[PATHLEN + 400], *p, *t = NULL;

	if (!XmStringGetLtoR(s->value, XmSTRING_DEFAULT_CHARSET, &t) || !t) return;
	snprintf(path, sizeof path, "%s", t);
	XtFree(t);
	/* a folder, or a file in it */
	if (!isdir(path) && (p = strrchr(path, '/'))) *p = 0;
	for (p = path + strlen(path); p > path + 1 && p[-1] == '/';) *--p = 0;
	if (strstr(path, "/..") && realpath(path, real)) snprintf(path, sizeof path, "%s", real);

	if (!look(path)) {
		snprintf(b, sizeof b, "There are no game files in this folder:\n%s\n\nPlease open the folder that holds diabdat.mpq,\nor spawn.mpq of the shareware version.\nThe names of the other files have to be in small letters.", path);
		look(folder);
		message(b, 0);
		return;
	}
	strcpy(folder, path);
	pickgame();
	XtDestroyWidget(XtParent(w));
	show();
	if (games[DIABLO].there && !games[HELLFIRE].there && has(folder, "hellfire.mpq"))
		say("Found, but Hellfire also needs hfmonk.mpq, hfmusic.mpq and hfvoice.mpq.");
	else
		say("%s found.", games[cur].title);
}

static void on_browse(Widget w, XtPointer c, XtPointer x)
{
	Arg a[8];
	XmString t = str("Folder of the game files"), d = str(isdir(folder) ? folder : home);
	Widget f;
	int k = 0;

	XtSetArg(a[k], XmNdialogTitle, t); k++;
	XtSetArg(a[k], XmNdirectory, d); k++;
	XtSetArg(a[k], XmNdialogStyle, XmDIALOG_PRIMARY_APPLICATION_MODAL); k++;
	XtSetArg(a[k], XmNautoUnmanage, False); k++;
	f = XmCreateFileSelectionDialog(top, "folder", a, k);
	XmStringFree(t);
	XmStringFree(d);
	XtUnmanageChild(XmFileSelectionBoxGetChild(f, XmDIALOG_HELP_BUTTON));
	XtAddCallback(f, XmNokCallback, on_folder, NULL);
	XtAddCallback(f, XmNcancelCallback, gone, NULL);
	XtManageChild(f);
}

/* ---------- playing ---------- */

static void ended(int st)
{
	char b[600], rld[PATHLEN], first[300] = "";
	const char* title = games[cur].title;
	FILE* f;

	/* the same settings can be changed in the game */
	takeini();
	show();
	XtMapWidget(top);
	XRaiseWindow(dpy, XtWindow(top));
	if (WIFEXITED(st) && WEXITSTATUS(st) == 0) {
		say("%s has ended.", title);
		return;
	}
	join(rld, dir, "rld.log");
	if ((f = fopen(rld, "r"))) {
		if (!fgets(first, sizeof first, f)) first[0] = 0;
		fclose(f);
	}
	if (WIFSIGNALED(st) && (WTERMSIG(st) == SIGTERM || WTERMSIG(st) == SIGKILL || WTERMSIG(st) == SIGINT))
		sprintf(b, "%s was stopped from outside.", title);
	else if (WIFSIGNALED(st))
		sprintf(b, "%s has crashed (signal %d).", title, WTERMSIG(st));
	else if (first[0])
		sprintf(b, "DevilutionX could not be started:\n%s", first);
	else
		sprintf(b, "%s stopped with an error (%d).", title, WEXITSTATUS(st));
	strcat(b, "\n\nThe end of the log usually says why.");
	say("%s did not end normally.", title);
	message(b, 1);
}

static void watch(XtPointer c, XtIntervalId* id)
{
	int st;
	pid_t p = waitpid(child, &st, WNOHANG);
	if (p == child || (p < 0 && errno == ECHILD)) {
		child = 0;
		ended(p > 0 ? st : 0);
	} else
		XtAppAddTimeOut(app, 300, watch, NULL);
}

static void on_play(Widget w, XtPointer c, XtPointer x)
{
	static char rldargs[PATHLEN + 40], lib[PATHLEN + 60];
	char log[PATHLEN], rld[PATHLEN], root[PATHLEN];
	int fd;

	if (cur < 0 || child) return;
	look(folder);
	if (!games[cur].there) {
		message("The game files are not there any more.\nIs their disk mounted?", 0);
		pickgame();
		show();
		return;
	}
	if (!program[0]) {
		message("DevilutionX itself was not found next to this launcher.", 0);
		return;
	}
	if (access(saves, W_OK) != 0) {
		char b[PATHLEN + 100];
		snprintf(b, sizeof b, "You may not write to the folder for saved games:\n%s", saves);
		message(b, 0);
		return;
	}
	if (!save()) return;
	join(log, dir, "log");
	join(rld, dir, "rld.log");
	unlink(rld);
	if ((fd = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
		say("Cannot write %s: %s", log, strerror(errno));
		return;
	}
	strcpy(root, program);
	*strrchr(root, '/') = 0;
	say("Starting %s...", games[cur].title);
	XmUpdateDisplay(top);
	child = fork();
	if (child == 0) {
		dup2(fd, 1);
		dup2(fd, 2);
		if (fd > 2) close(fd);
		/* SGI's OpenGL needs SGI's own X libraries, so nothing else may be in here */
		snprintf(lib, sizeof lib, "LD_LIBRARYN32_PATH=%s/lib:/usr/lib32", root);
		putenv(lib);
		putenv("SDL_VIDEO_X11_NODIRECTCOLOR=1");
		snprintf(rldargs, sizeof rldargs, "_RLD_ARGS=-log %s", rld);
		putenv(rldargs);
		if (!cores) {
			struct rlimit none = { 0, 0 };
			setrlimit(RLIMIT_CORE, &none);
		}
		/* the game looks for its "assets" folder here */
		if (chdir(root) == 0)
			execl(program, program, games[cur].flag, "--data-dir", folder, "--save-dir", saves, "--config-dir", saves, (char*) NULL);
		fprintf(stderr, "Cannot start %s: %s\n", program, strerror(errno));
		_exit(127);
	}
	close(fd);
	if (child < 0) {
		child = 0;
		say("Cannot start DevilutionX: %s", strerror(errno));
		return;
	}
	XWithdrawWindow(dpy, XtWindow(top), DefaultScreen(dpy));
	XtAppAddTimeOut(app, 300, watch, NULL);
}

/* ---------- building the window ---------- */

typedef struct {
	const char* text;
	int value;
} Choice;

/* A label and an option menu under "above" */
static Widget option(Widget form, Widget above, const char* text, const Choice* c, int n, int what, Widget* label)
{
	Widget pull, menu, b, l;
	Arg a[8];
	XmString s;
	int i, k = 0;

	pull = XmCreatePulldownMenu(form, "pull", NULL, 0);
	for (i = 0; i < n; i++) {
		s = str(c[i].text);
		b = XtVaCreateManagedWidget("choice", xmPushButtonWidgetClass, pull, XmNlabelString, s,
					    XmNuserData, (XtPointer) (long) c[i].value, NULL);
		XmStringFree(s);
		XtAddCallback(b, XmNactivateCallback, on_option, (XtPointer) (long) what);
	}
	XtSetArg(a[k], XmNsubMenuId, pull);
	k++;
	XtSetArg(a[k], XmNtopAttachment, above ? XmATTACH_WIDGET : XmATTACH_FORM);
	k++;
	if (above) {
		XtSetArg(a[k], XmNtopWidget, above);
		k++;
	}
	XtSetArg(a[k], XmNleftAttachment, XmATTACH_POSITION);
	k++;
	XtSetArg(a[k], XmNleftPosition, 28);
	k++;
	menu = XmCreateOptionMenu(form, "menu", a, k);
	XtUnmanageChild(XmOptionLabelGadget(menu));
	s = str(text);
	l = XtVaCreateManagedWidget("label", xmLabelWidgetClass, form, XmNlabelString, s,
				    XmNtopAttachment, XmATTACH_OPPOSITE_WIDGET, XmNtopWidget, menu,
				    XmNbottomAttachment, XmATTACH_OPPOSITE_WIDGET, XmNbottomWidget, menu,
				    XmNleftAttachment, XmATTACH_FORM, NULL);
	XmStringFree(s);
	XtManageChild(menu);
	if (label) *label = l;
	return menu;
}

static Widget tick(Widget form, Widget above, int pos, const char* text, int what)
{
	XmString s = str(text);
	Widget t = XtVaCreateManagedWidget("tick", xmToggleButtonWidgetClass, form, XmNlabelString, s,
					   XmNtopAttachment, above ? XmATTACH_WIDGET : XmATTACH_FORM, XmNtopWidget, above,
					   XmNleftAttachment, XmATTACH_POSITION, XmNleftPosition, pos, NULL);
	XmStringFree(s);
	XtAddCallback(t, XmNvalueChangedCallback, on_toggle, (XtPointer) (long) what);
	return t;
}

/* A titled frame under "above"; returns the form in it */
static Widget section(Widget parent, Widget above, const char* title)
{
	Widget f = XtVaCreateManagedWidget("frame", xmFrameWidgetClass, parent,
					   XmNtopAttachment, above ? XmATTACH_WIDGET : XmATTACH_FORM, XmNtopWidget, above,
					   XmNleftAttachment, XmATTACH_FORM, XmNrightAttachment, XmATTACH_FORM, NULL);
	XmString s = str(title);
	XtVaCreateManagedWidget("title", xmLabelWidgetClass, f, XmNlabelString, s,
				XmNchildType, XmFRAME_TITLE_CHILD, NULL);
	XmStringFree(s);
	return XtVaCreateManagedWidget("inside", xmFormWidgetClass, f, XmNhorizontalSpacing, 8, XmNverticalSpacing, 4, NULL);
}

static Widget button(Widget form, int col, const char* text, XtCallbackProc cb)
{
	XmString s = str(text);
	Widget b = XtVaCreateManagedWidget("button", xmPushButtonWidgetClass, form, XmNlabelString, s,
					   XmNleftAttachment, XmATTACH_POSITION, XmNleftPosition, col,
					   XmNrightAttachment, XmATTACH_POSITION, XmNrightPosition, col + 1,
					   XmNtopAttachment, XmATTACH_FORM, XmNbottomAttachment, XmATTACH_FORM, NULL);
	XmStringFree(s);
	XtAddCallback(b, XmNactivateCallback, cb, NULL);
	return b;
}

static Widget volume(Widget form, Widget above, const char* text, int what)
{
	XmString s = str(text);
	Widget v = XtVaCreateManagedWidget("volume", xmScaleWidgetClass, form, XmNorientation, XmHORIZONTAL,
		XmNshowValue, True, XmNminimum, 0, XmNmaximum, 100, XmNscaleMultiple, 10,
		XmNtopAttachment, above ? XmATTACH_WIDGET : XmATTACH_FORM, XmNtopWidget, above,
		XmNleftAttachment, XmATTACH_POSITION, XmNleftPosition, 28,
		XmNrightAttachment, XmATTACH_FORM, NULL);
	XtVaCreateManagedWidget("label", xmLabelWidgetClass, form, XmNlabelString, s,
		XmNbottomAttachment, XmATTACH_OPPOSITE_WIDGET, XmNbottomWidget, v,
		XmNleftAttachment, XmATTACH_FORM, NULL);
	XmStringFree(s);
	XtAddCallback(v, XmNvalueChangedCallback, on_volume, (XtPointer) (long) what);
	return v;
}

static void build(void)
{
	static const Choice draw[] = { { "OpenGL, scaled to the screen", 1 }, { "Plain, in the monitor's own mode", 0 } };
	static const Choice quality[] = { { "Smooth", 2 }, { "Sharp pixels", 0 } };
	static const Choice limit[] = { { "60 a second", 2 }, { "No limit", 0 } };
	static const Choice rate[] = { { "22 kHz (as recorded)", 22050 }, { "44 kHz", 44100 }, { "48 kHz", 48000 } };
	Choice res[64];
	char names[64][40];
	Widget form, in, b, *kids, pull;
	XmString s;
	int i;

	form = XtVaCreateWidget("main", xmFormWidgetClass, top, XmNhorizontalSpacing, 10, XmNverticalSpacing, 8, NULL);

	in = section(form, NULL, "Game");
	for (i = 0; i < GAMES; i++) {
		s = str(games[i].title);
		games[i].toggle = XtVaCreateManagedWidget("game", xmToggleButtonWidgetClass, in, XmNlabelString, s,
			XmNindicatorType, XmONE_OF_MANY, XmNtopAttachment, XmATTACH_FORM,
			XmNleftAttachment, i ? XmATTACH_POSITION : XmATTACH_FORM, XmNleftPosition, 28 + 28 * (i - 1), NULL);
		XmStringFree(s);
		XtAddCallback(games[i].toggle, XmNvalueChangedCallback, on_game, (XtPointer) (long) i);
	}
	s = str("Browse...");
	b = XtVaCreateManagedWidget("browse", xmPushButtonWidgetClass, in, XmNlabelString, s,
		XmNtopAttachment, XmATTACH_WIDGET, XmNtopWidget, games[0].toggle, XmNrightAttachment, XmATTACH_FORM, NULL);
	XmStringFree(s);
	XtAddCallback(b, XmNactivateCallback, on_browse, NULL);
	s = str("Game files:");
	XtVaCreateManagedWidget("label", xmLabelWidgetClass, in, XmNlabelString, s,
		XmNtopAttachment, XmATTACH_OPPOSITE_WIDGET, XmNtopWidget, b,
		XmNbottomAttachment, XmATTACH_OPPOSITE_WIDGET, XmNbottomWidget, b, XmNleftAttachment, XmATTACH_FORM, NULL);
	XmStringFree(s);
	folderL = XtVaCreateManagedWidget("folder", xmLabelWidgetClass, in,
		XmNalignment, XmALIGNMENT_BEGINNING, XmNrecomputeSize, False, XmNwidth, 330,
		XmNtopAttachment, XmATTACH_OPPOSITE_WIDGET, XmNtopWidget, b,
		XmNbottomAttachment, XmATTACH_OPPOSITE_WIDGET, XmNbottomWidget, b,
		XmNleftAttachment, XmATTACH_POSITION, XmNleftPosition, 28,
		XmNrightAttachment, XmATTACH_WIDGET, XmNrightWidget, b, NULL);

	in = section(form, XtParent(in), "Display");
	scaleM = option(in, NULL, "Drawing:", draw, XtNumber(draw), SCALE, NULL);
	if (!haveGL) {
		XtVaGetValues(scaleM, XmNsubMenuId, &pull, NULL);
		XtVaGetValues(pull, XmNchildren, &kids, NULL);
		XtSetSensitive(kids[0], False);
	}
	for (i = 0; i < numsizes; i++) {
		sprintf(names[i], "%d x %d%s", sizes[i].w, sizes[i].h, sizes[i].w == 640 && sizes[i].h == 480 ? " (original, fastest)" : "");
		res[i].text = names[i];
		res[i].value = sizes[i].w * 10000 + sizes[i].h;
	}
	resM = option(in, scaleM, "Resolution:", res, numsizes, WIDTH, NULL);
	qualityM = option(in, resM, "Scaling:", quality, XtNumber(quality), QUALITY, &qualityL);
	ticks[FULLSCREEN] = tick(in, qualityM, 28, "Full screen", FULLSCREEN);

	in = section(form, XtParent(in), "Sound");
	soundS = volume(in, NULL, "Effects:", SOUND);
	musicS = volume(in, soundS, "Music:", MUSIC);

	in = section(form, XtParent(in), "Options");
	ticks[INTRO] = tick(in, NULL, 0, "Play the opening film", INTRO);
	ticks[FPS] = tick(in, NULL, 50, "Show the frame rate", FPS);

	s = str("Advanced >>");
	advB = XtVaCreateManagedWidget("advanced", xmPushButtonWidgetClass, form, XmNlabelString, s,
		XmNrecomputeSize, False, XmNtopAttachment, XmATTACH_WIDGET, XmNtopWidget, XtParent(in),
		XmNleftAttachment, XmATTACH_FORM, NULL);
	XmStringFree(s);
	XtAddCallback(advB, XmNactivateCallback, on_advanced, NULL);

	in = section(form, advB, "Advanced");
	advFrame = XtParent(in);
	limitM = option(in, NULL, "Highest frame rate:", limit, XtNumber(limit), LIMIT, NULL);
	rateM = option(in, limitM, "Sound quality:", rate, XtNumber(rate), RATE, NULL);
	ticks[WHOLE] = tick(in, rateM, 0, "Scale by whole numbers only", WHOLE);
	ticks[RUN] = tick(in, rateM, 50, "Run in town", RUN);
	ticks[XPBAR] = tick(in, ticks[WHOLE], 0, "Experience bar", XPBAR);
	ticks[HEALTHBAR] = tick(in, ticks[WHOLE], 50, "Health bar of enemies", HEALTHBAR);
	ticks[GOLD] = tick(in, ticks[XPBAR], 0, "Pick up gold when close to it", GOLD);

	advBelow = XtVaCreateManagedWidget("line", xmSeparatorWidgetClass, form, XmNtopAttachment, XmATTACH_WIDGET,
		XmNtopWidget, advB, XmNleftAttachment, XmATTACH_FORM, XmNrightAttachment, XmATTACH_FORM, NULL);
	buttons = XtVaCreateManagedWidget("buttons", xmFormWidgetClass, form, XmNfractionBase, 4, XmNhorizontalSpacing, 4,
		XmNtopAttachment, XmATTACH_WIDGET, XmNtopWidget, advBelow,
		XmNleftAttachment, XmATTACH_FORM, XmNrightAttachment, XmATTACH_FORM, NULL);
	playB = button(buttons, 0, "Play", on_play);
	button(buttons, 1, "Save settings", on_save);
	button(buttons, 2, "View log", on_log);
	button(buttons, 3, "Quit", on_quit);
	status = XtVaCreateManagedWidget("status", xmLabelWidgetClass, form, XmNalignment, XmALIGNMENT_BEGINNING,
		XmNrecomputeSize, False, XmNtopAttachment, XmATTACH_WIDGET, XmNtopWidget, buttons,
		XmNleftAttachment, XmATTACH_FORM, XmNrightAttachment, XmATTACH_FORM,
		XmNbottomAttachment, XmATTACH_FORM, NULL);
	say("%s", "");
	show();
	layout();
	XtVaSetValues(form, XmNinitialFocus, buttons, XmNdefaultButton, playB, NULL);
	XtVaSetValues(buttons, XmNinitialFocus, playB, NULL);
	XtManageChild(form);
}

/* ---------- start ---------- */

static void findself(const char* arg)
{
	char p[PATHLEN], real[PATH_MAX], *path, *e, *s;

	p[0] = 0;
	if (strchr(arg, '/'))
		snprintf(p, sizeof p, "%s", arg);
	else if ((path = getenv("PATH")) && (path = strdup(path))) {
		for (s = strtok_r(path, ":", &e); s; s = strtok_r(NULL, ":", &e)) {
			join(p, s, arg);
			if (access(p, X_OK) == 0 && isfile(p)) break;
			p[0] = 0;
		}
		free(path);
	}
	if (!p[0] || !realpath(p, real)) strcpy(real, "./x");
	*strrchr(real, '/') = 0;
	snprintf(exedir, PATHLEN, "%s", real[0] ? real : "/");
}

/* like mkdir -p */
static void makedirs(const char* path)
{
	char b[PATHLEN], *p;
	snprintf(b, sizeof b, "%s", path);
	for (p = b + 1; *p; p++) {
		if (*p != '/') continue;
		*p = 0;
		mkdir(b, 0755);
		*p = '/';
	}
	mkdir(b, 0755);
}

int main(int argc, char** argv)
{
	static String fallback[] = {
		"*sgiMode: True", "*useSchemes: all", "*keyboardFocusPolicy: explicit",
		"*log*text.fontList: -*-screen-medium-r-normal--13-*-*-*-*-*-iso8859-1,fixed", NULL
	};
	char p[PATHLEN];
	const char *h = getenv("HOME"), *data = getenv("XDG_DATA_HOME");
	int a, b, c;

	snprintf(home, sizeof home, "%s", h ? h : ".");
	join(dir, home, ".devilutionx-launcher");
	mkdir(dir, 0755);
	findself(argv[0]);

	XtSetLanguageProc(NULL, NULL, NULL);
	top = XtVaAppInitialize(&app, "DevilutionxLauncher", NULL, 0, &argc, argv, fallback,
		XmNtitle, "DevilutionX", XmNiconName, "Diablo", XmNallowShellResize, True, NULL);
	dpy = XtDisplay(top);
	fcntl(ConnectionNumber(dpy), F_SETFD, FD_CLOEXEC);
	haveGL = XQueryExtension(dpy, "GLX", &a, &b, &c);

	/* where the game itself keeps them */
	if (data && data[0])
		join(saves, data, "diasurgical/devilution");
	else
		join(saves, home, ".local/share/diasurgical/devilution");
	join(p, exedir, "devilutionx-launcher.defaults");
	load(p);
	join(p, dir, "settings");
	load(p);
	makedirs(saves);
	if (!program[0]) join(program, exedir, "devilutionx");
	if (program[0] != '/' || access(program, X_OK) != 0) program[0] = 0;

	if (!look(folder)) {
		/* the places where the game would look, too */
		const char* places[4];
		int i;
		places[0] = saves;
		places[1] = exedir;
		places[2] = "/usr/local/share/diasurgical/devilutionx";
		places[3] = "/usr/share/diasurgical/devilutionx";
		for (i = 0; i < 4; i++) {
			if (!look(places[i])) continue;
			snprintf(folder, sizeof folder, "%s", places[i]);
			break;
		}
	}
	pickgame();
	takeini();
	findsizes();
	addsize(640, 480);
	if (set[WIDTH] >= 640 && set[HEIGHT] >= 480) addsize(set[WIDTH], set[HEIGHT]);

	build();
	XtRealizeWidget(top);
	if (!program[0])
		say("DevilutionX itself was not found next to this launcher.");
	else if (cur < 0)
		say("Press Browse... to show where diabdat.mpq is.");
	XtAppMainLoop(app);
	return 0;
}
