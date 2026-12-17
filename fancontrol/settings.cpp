// --------------------------------------------------------------
//
//  Thinkpad Fan Control
//
// --------------------------------------------------------------
//
//	This program and source code is in the public domain.
//
//	The author claims no copyright, copyleft, license or
//	whatsoever for the program itself.  You may use, reuse or
//	distribute it's binaries or source code in any desired way
//	or form, Useage of binaries or source shall be entirely and
//	without exception at your own risk.
//
// --------------------------------------------------------------

#include "_prec.h"
#include "fancontrol.h"
#include "res/settings_ids.h"

#include <comdef.h>
#include <sddl.h>
#include <taskschd.h>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
#include <fstream>
#include <sstream>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#ifdef _DEBUG
#pragma comment(lib, "comsuppwd.lib")
#else
#pragma comment(lib, "comsuppw.lib")
#endif

namespace {

const int MAX_SETTINGS_LEVELS = 31;
const int NUM_SENSORS = 12;
const int NUM_HOTKEYS = 9;

struct LevelEntry {
	int temp;
	int fan;
	int hystUp;
	int hystDown;
};

struct SensorEntry {
	char name[4];
	int offset;
	int minTemp;
	int maxTemp;
};

struct HotkeyEntry {
	int method;
	int key;
};

struct SettingsState {
	int active;
	int cycle;
	int processPriority;
	int maxReadErrors;
	int manFanSpeed;
	int manModeExit;
	int fanBeepFreq;
	int fanBeepDur;
	int fanSpeedLowByte;
	int useTWR;

	int startMinimized;
	int stayOnTop;
	int slimDialog;
	int noBallons;
	int noWaitMessage;

	int showTempIcon;
	int showTraySensorMax;
	int iconColorFan;
	int lev64Norm;
	int iconCycle;
	int reIcCycle;
	int iconFontSize;
	int iconLevels[3];

	int secWinUptime;
	int secStartDelay;
	int log2File;
	int log2Csv;

	int noExtSensor;
	int bluetoothEdr;
	int showBiasedTemps;
	int showAll;

	char ignoreSensors[256];

	SensorEntry sensors[NUM_SENSORS];

	char menuLabel1[32];
	char menuLabel2[32];
	LevelEntry levels1[MAX_SETTINGS_LEVELS];
	int levelCount1;
	LevelEntry levels2[MAX_SETTINGS_LEVELS];
	int levelCount2;
	int profile2Enabled;

	HotkeyEntry hotkeys[NUM_HOTKEYS];
};

struct SettingsContext {
	SettingsState state;
	bool startupEnabled;
	bool startupRequested;
	int smartProfile;
	int selectedLevel;
	int sensorIndex;
	HWND pageGeneral;
	HWND pageSmart;
	HWND pageSensors;
	HWND pageInterface;
	HWND pageHotkeys;
};

const char* const kHotkeyNames[NUM_HOTKEYS] = {
	"HK_BIOS", "HK_Smart", "HK_Manual", "HK_SM1", "HK_SM2",
	"HK_TG_BS", "HK_TG_BM", "HK_TG_MS", "HK_TG_12"
};

const char* const kHotkeyNamesLower[NUM_HOTKEYS] = {
	"hk_bios", "hk_smart", "hk_manual", "hk_sm1", "hk_sm2",
	"hk_tg_bs", "hk_tg_bm", "hk_tg_ms", "hk_tg_12"
};

// ------------------------------------------------------------------
// string helpers
// ------------------------------------------------------------------
std::string Trim(const std::string& s) {
	size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return "";
	size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

std::string ToLower(const std::string& s) {
	std::string r = s;
	for (size_t i = 0; i < r.size(); ++i)
		r[i] = (char)tolower((unsigned char)r[i]);
	return r;
}

bool KeyIs(const std::string& key, const char* name) {
	return _stricmp(key.c_str(), name) == 0;
}

bool ParseIndexedKey(const std::string& key, const char* prefix, int* number) {
	size_t len = strlen(prefix);
	if (_strnicmp(key.c_str(), prefix, len) != 0) return false;
	const char* p = key.c_str() + len;
	if (*p == '\0') return false;
	char* end = NULL;
	long v = strtol(p, &end, 10);
	if (end == p || *end != '\0') return false;
	*number = (int)v;
	return true;
}

void CopyString(char* dst, size_t dstSize, const std::string& src) {
	strncpy_s(dst, dstSize, src.c_str(), _TRUNCATE);
}

// ------------------------------------------------------------------
// default settings (match FANCONTROL constructor defaults)
// ------------------------------------------------------------------
void InitSettingsDefaults(SettingsState* s) {
	memset(s, 0, sizeof(*s));

	s->active = 0;
	s->cycle = 5;
	s->processPriority = 2;
	s->maxReadErrors = 10;
	s->manFanSpeed = 7;
	s->manModeExit = 80;
	s->fanBeepFreq = 440;
	s->fanBeepDur = 50;
	s->fanSpeedLowByte = 0x84;
	s->useTWR = 0;

	s->startMinimized = 0;
	s->stayOnTop = 0;
	s->slimDialog = 0;
	s->noBallons = 0;
	s->noWaitMessage = 1;

	s->showTempIcon = 1;
	s->showTraySensorMax = 0;
	s->iconColorFan = 0;
	s->lev64Norm = 0;
	s->iconCycle = 1;
	s->reIcCycle = 0;
	s->iconFontSize = 9;
	s->iconLevels[0] = 50;
	s->iconLevels[1] = 55;
	s->iconLevels[2] = 60;

	s->secWinUptime = 0;
	s->secStartDelay = 0;
	s->log2File = 0;
	s->log2Csv = 0;

	s->noExtSensor = 0;
	s->bluetoothEdr = 0;
	s->showBiasedTemps = 0;
	s->showAll = 0;

	s->ignoreSensors[0] = '\0';

	const char* defaults[NUM_SENSORS] = {
		"cpu", "aps", "crd", "gpu", "bat", "x7d",
		"bat", "x7f", "bus", "pci", "pwr", "xc3"
	};
	for (int i = 0; i < NUM_SENSORS; ++i) {
		CopyString(s->sensors[i].name, sizeof(s->sensors[i].name), defaults[i]);
		s->sensors[i].offset = 0;
		s->sensors[i].minTemp = -1;
		s->sensors[i].maxTemp = -1;
	}

	CopyString(s->menuLabel1, sizeof(s->menuLabel1), "Smart Mode 1");
	CopyString(s->menuLabel2, sizeof(s->menuLabel2), "Smart Mode 2");

	const LevelEntry def1[] = {
		{50, 0, 0, 0}, {60, 1, 0, 0}, {70, 2, 0, 0}, {80, 4, 0, 0}, {90, 7, 0, 0}
	};
	s->levelCount1 = (int)(sizeof(def1) / sizeof(def1[0]));
	for (int i = 0; i < s->levelCount1; ++i) s->levels1[i] = def1[i];

	const LevelEntry def2[] = {
		{55, 3, 0, 0}, {60, 5, 0, 0}, {65, 7, 0, 0}, {70, 128, 0, 0}
	};
	s->levelCount2 = (int)(sizeof(def2) / sizeof(def2[0]));
	for (int i = 0; i < s->levelCount2; ++i) s->levels2[i] = def2[i];
	s->profile2Enabled = 0;

	for (int i = 0; i < NUM_HOTKEYS; ++i) {
		s->hotkeys[i].method = 0;
		s->hotkeys[i].key = 0;
	}
}

void ParseMenuLabel(const std::string& val, char* dst, size_t dstSize) {
	std::string out;
	for (size_t i = 0; i < val.size(); ++i) {
		char c = val[i];
		if (c == '/') break;
		if (c != '\t' && c != '\r' && c != '\n') out.push_back(c);
	}
	out = Trim(out);
	CopyString(dst, dstSize, out);
}

void ParseHotkeyValue(const std::string& val, int* method, int* key) {
	*method = 0;
	*key = 0;
	const char* p = val.c_str();
	while (*p == ' ' || *p == '\t') ++p;
	if (*p < '0' || *p > '9') return;
	*method = *p - '0';
	++p;
	while (*p == ' ' || *p == '\t') ++p;
	if (*p == '\0') return;
	char c = (char)toupper((unsigned char)*p);
	if (c == 'F' && p[1] >= '1' && p[1] <= '9') {
		*key = VK_F1 + (p[1] - '1');
	}
	else {
		*key = (unsigned char)c;
	}
}

// ------------------------------------------------------------------
// INI loading
// ------------------------------------------------------------------
bool LoadSettingsFromIni(const char* path, SettingsState* s) {
	std::ifstream file(path, std::ios::binary);
	if (!file.is_open()) return false;

	LevelEntry parsed1[MAX_SETTINGS_LEVELS];
	LevelEntry parsed2[MAX_SETTINGS_LEVELS];
	int parsedCount1 = 0;
	int parsedCount2 = 0;

	std::string line;
	while (std::getline(file, line)) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		std::string trimmed = Trim(line);
		if (trimmed.empty()) continue;
		if (trimmed[0] == '/' || trimmed[0] == '#' || trimmed[0] == ';') continue;

		size_t eq = trimmed.find('=');
		if (eq == std::string::npos) continue;
		std::string key = Trim(trimmed.substr(0, eq));
		std::string val = trimmed.substr(eq + 1);
		std::string tv = Trim(val);

		if (KeyIs(key, "UseTWR")) s->useTWR = atoi(tv.c_str());
		else if (KeyIs(key, "Active")) s->active = atoi(tv.c_str());
		else if (KeyIs(key, "ManFanSpeed")) s->manFanSpeed = atoi(tv.c_str());
		else if (KeyIs(key, "ManModeExit")) s->manModeExit = atoi(tv.c_str());
		else if (KeyIs(key, "ProcessPriority")) s->processPriority = atoi(tv.c_str());
		else if (KeyIs(key, "Cycle")) s->cycle = atoi(tv.c_str());
		else if (KeyIs(key, "IconCycle")) s->iconCycle = atoi(tv.c_str());
		else if (KeyIs(key, "ReIcCycle")) s->reIcCycle = atoi(tv.c_str());
		else if (KeyIs(key, "IconFontSize")) s->iconFontSize = atoi(tv.c_str());
		else if (KeyIs(key, "FanSpeedLowByte")) s->fanSpeedLowByte = atoi(tv.c_str());
		else if (KeyIs(key, "NoExtSensor")) s->noExtSensor = atoi(tv.c_str());
		else if (KeyIs(key, "SlimDialog")) s->slimDialog = atoi(tv.c_str()) ? 1 : 0;
		else if (KeyIs(key, "NoWaitMessage")) s->noWaitMessage = atoi(tv.c_str());
		else if (KeyIs(key, "StartMinimized")) s->startMinimized = atoi(tv.c_str());
		else if (KeyIs(key, "NoBallons")) s->noBallons = atoi(tv.c_str());
		else if (KeyIs(key, "IconColorFan")) s->iconColorFan = atoi(tv.c_str());
		else if (KeyIs(key, "Lev64Norm")) s->lev64Norm = atoi(tv.c_str());
		else if (KeyIs(key, "BluetoothEDR")) s->bluetoothEdr = atoi(tv.c_str());
		else if (KeyIs(key, "ShowBiasedTemps")) s->showBiasedTemps = atoi(tv.c_str());
		else if (KeyIs(key, "MaxReadErrors")) s->maxReadErrors = atoi(tv.c_str());
		else if (KeyIs(key, "SecWinUptime")) s->secWinUptime = atoi(tv.c_str());
		else if (KeyIs(key, "SecStartDelay")) s->secStartDelay = atoi(tv.c_str());
		else if (KeyIs(key, "Log2File")) s->log2File = atoi(tv.c_str());
		else if (KeyIs(key, "StayOnTop")) s->stayOnTop = atoi(tv.c_str());
		else if (KeyIs(key, "Log2csv")) s->log2Csv = atoi(tv.c_str());
		else if (KeyIs(key, "ShowAll")) s->showAll = atoi(tv.c_str());
		else if (KeyIs(key, "ShowTempIcon")) s->showTempIcon = atoi(tv.c_str());
		else if (KeyIs(key, "ShowTraySensorMax")) s->showTraySensorMax = atoi(tv.c_str()) != 0;
		else if (KeyIs(key, "MenuLabelSM1")) ParseMenuLabel(val, s->menuLabel1, sizeof(s->menuLabel1));
		else if (KeyIs(key, "MenuLabelSM2")) ParseMenuLabel(val, s->menuLabel2, sizeof(s->menuLabel2));
		else if (KeyIs(key, "FanBeep")) {
			int freq = 0, dur = 0;
			if (sscanf_s(tv.c_str(), "%d %d", &freq, &dur) >= 2) {
				s->fanBeepFreq = freq;
				s->fanBeepDur = dur;
			}
		}
		else if (KeyIs(key, "IconLevels")) {
			int a = 0, b = 0, c = 0;
			if (sscanf_s(tv.c_str(), "%d %d %d", &a, &b, &c) >= 3) {
				s->iconLevels[0] = a;
				s->iconLevels[1] = b;
				s->iconLevels[2] = c;
			}
		}
		else if (KeyIs(key, "IgnoreSensors")) {
			std::string ig;
			for (size_t i = 0; i < val.size(); ++i) {
				char c = val[i];
				if (c != ' ' && c != '\t' && c != '\r' && c != '\n') ig.push_back(c);
			}
			CopyString(s->ignoreSensors, sizeof(s->ignoreSensors), ig);
		}
		else if (KeyIs(key, "Level")) {
			LevelEntry e = {0, 0, 0, 0};
			int n = sscanf_s(tv.c_str(), "%d %d %d %d", &e.temp, &e.fan, &e.hystUp, &e.hystDown);
			if (n >= 2 && parsedCount1 < MAX_SETTINGS_LEVELS) parsed1[parsedCount1++] = e;
		}
		else if (KeyIs(key, "Level2")) {
			LevelEntry e = {0, 0, 0, 0};
			int n = sscanf_s(tv.c_str(), "%d %d %d %d", &e.temp, &e.fan, &e.hystUp, &e.hystDown);
			if (n >= 2 && parsedCount2 < MAX_SETTINGS_LEVELS) parsed2[parsedCount2++] = e;
		}
		else {
			int idx = 0;
			if (ParseIndexedKey(key, "SensorName", &idx) && idx >= 1 && idx <= NUM_SENSORS) {
				std::string name = Trim(val);
				if (name.size() > 3) name.resize(3);
				CopyString(s->sensors[idx - 1].name, sizeof(s->sensors[idx - 1].name), name);
			}
			else if (ParseIndexedKey(key, "SensorOffset", &idx) && idx >= 1 && idx <= NUM_SENSORS) {
				int off = 0, mn = -1, mx = -1;
				int n = sscanf_s(tv.c_str(), "%d %d %d", &off, &mn, &mx);
				if (n >= 1) {
					s->sensors[idx - 1].offset = off;
					s->sensors[idx - 1].minTemp = mn;
					s->sensors[idx - 1].maxTemp = mx;
				}
			}
			else {
				for (int h = 0; h < NUM_HOTKEYS; ++h) {
					if (KeyIs(key, kHotkeyNames[h])) {
						ParseHotkeyValue(tv, &s->hotkeys[h].method, &s->hotkeys[h].key);
						break;
					}
				}
			}
		}
	}
	if (file.bad()) return false;

	if (parsedCount1 > 0) {
		s->levelCount1 = parsedCount1;
		for (int i = 0; i < parsedCount1; ++i) s->levels1[i] = parsed1[i];
	}
	if (parsedCount2 > 0) {
		s->levelCount2 = parsedCount2;
		for (int i = 0; i < parsedCount2; ++i) s->levels2[i] = parsed2[i];
		s->profile2Enabled = (parsed2[0].temp != 0) ? 1 : 0;
	}
	else {
		s->profile2Enabled = 0;
	}
	return true;
}

// ------------------------------------------------------------------
// INI saving (preserves comments and unrelated lines)
// ------------------------------------------------------------------
struct KeyValue {
	const char* key;
	std::string lower;
	std::string value;
	bool replaced;
};

std::string IntToString(int v) {
	char buf[32];
	sprintf_s(buf, sizeof(buf), "%d", v);
	return std::string(buf);
}

bool IsGeneratedGroupKey(const std::string& lowerKey) {
	if (lowerKey == "level" || lowerKey == "level2") return true;
	int idx = 0;
	if (ParseIndexedKey(lowerKey, "sensorname", &idx) && idx >= 1 && idx <= NUM_SENSORS) return true;
	if (ParseIndexedKey(lowerKey, "sensoroffset", &idx) && idx >= 1 && idx <= NUM_SENSORS) return true;
	for (int i = 0; i < NUM_HOTKEYS; ++i) {
		if (lowerKey == kHotkeyNamesLower[i]) return true;
	}
	return false;
}

void FormatHotkeyToken(int key, char* buf, size_t bufSize) {
	if (key >= VK_F1 && key <= VK_F9) {
		sprintf_s(buf, bufSize, "F%d", key - VK_F1 + 1);
	}
	else if (key > 0 && key < 128 && isprint((unsigned char)key)) {
		buf[0] = (char)toupper((unsigned char)key);
		buf[1] = '\0';
	}
	else {
		buf[0] = '\0';
	}
}

bool SaveSettingsToIni(const char* path, const SettingsState& s, std::string* error) {
	std::vector<KeyValue> singles;

	char labelBuf[64];
	char tmp[512];

	auto addInt = [&](const char* key, int value) {
		KeyValue kv;
		kv.key = key;
		kv.lower = ToLower(std::string(key));
		kv.value = IntToString(value);
		kv.replaced = false;
		singles.push_back(kv);
	};
	auto addStr = [&](const char* key, const std::string& value) {
		KeyValue kv;
		kv.key = key;
		kv.lower = ToLower(std::string(key));
		kv.value = value;
		kv.replaced = false;
		singles.push_back(kv);
	};

	addInt("Active", s.active);
	addInt("ManFanSpeed", s.manFanSpeed);
	addInt("ManModeExit", s.manModeExit);
	addInt("StayOnTop", s.stayOnTop);
	addInt("SlimDialog", s.slimDialog);
	addInt("BluetoothEDR", s.bluetoothEdr);
	addInt("ProcessPriority", s.processPriority);
	addInt("NoBallons", s.noBallons);
	addInt("Cycle", s.cycle);
	addInt("NoExtSensor", s.noExtSensor);
	addInt("StartMinimized", s.startMinimized);
	addInt("IconCycle", s.iconCycle);
	addInt("ShowTempIcon", s.showTempIcon);
	addInt("ShowTraySensorMax", s.showTraySensorMax);
	addInt("SecWinUptime", s.secWinUptime);
	addInt("SecStartDelay", s.secStartDelay);
	addInt("NoWaitMessage", s.noWaitMessage);
	addInt("ReIcCycle", s.reIcCycle);

	sprintf_s(tmp, sizeof(tmp), "%d %d %d", s.iconLevels[0], s.iconLevels[1], s.iconLevels[2]);
	addStr("IconLevels", tmp);

	sprintf_s(tmp, sizeof(tmp), "%d %d", s.fanBeepFreq, s.fanBeepDur);
	addStr("FanBeep", tmp);

	addInt("MaxReadErrors", s.maxReadErrors);
	addInt("Log2File", s.log2File);
	addInt("Log2csv", s.log2Csv);
	addStr("IgnoreSensors", s.ignoreSensors);

	addInt("ShowBiasedTemps", s.showBiasedTemps);
	addInt("ShowAll", s.showAll);

	std::string label1 = Trim(s.menuLabel1) + "/";
	std::string label2 = Trim(s.menuLabel2) + "/";
	addStr("MenuLabelSM1", label1);
	addStr("MenuLabelSM2", label2);

	addInt("IconColorFan", s.iconColorFan);
	addInt("Lev64Norm", s.lev64Norm);
	addInt("UseTWR", s.useTWR);
	addInt("IconFontSize", s.iconFontSize);
	addInt("FanSpeedLowByte", s.fanSpeedLowByte);

	// read existing file
	std::string content;
	{
		std::ifstream in(path, std::ios::binary);
		if (in.is_open()) {
			char block[4096];
			while (in.read(block, sizeof(block)) || in.gcount())
				content.append(block, static_cast<size_t>(in.gcount()));
			if (in.bad() || !in.eof()) {
				if (error) *error = "Cannot read existing configuration.";
				return false;
			}
		}
		else if (errno != ENOENT) {
			if (error) *error = "Cannot open existing configuration.";
			return false;
		}
	}
	bool useCrLf = (content.find("\r\n") != std::string::npos) || content.empty();

	std::vector<std::string> inputLines;
	{
		std::istringstream iss(content);
		std::string line;
		while (std::getline(iss, line)) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			inputLines.push_back(line);
		}
	}

	std::vector<std::string> outputLines;
	for (size_t li = 0; li < inputLines.size(); ++li) {
		const std::string& line = inputLines[li];
		std::string t = Trim(line);
		if (t.empty()) {
			outputLines.push_back(line);
			continue;
		}
		if (t[0] == '/' || t[0] == '#' || t[0] == ';') {
			outputLines.push_back(line);
			continue;
		}
		size_t eq = t.find('=');
		if (eq == std::string::npos) {
			outputLines.push_back(line);
			continue;
		}
		std::string key = Trim(t.substr(0, eq));
		std::string lowerKey = ToLower(key);

		if (IsGeneratedGroupKey(lowerKey)) {
			// replaced by generated lines appended below
			continue;
		}

		bool matched = false;
		for (size_t i = 0; i < singles.size(); ++i) {
			if (singles[i].lower == lowerKey) {
				if (!singles[i].replaced) {
					outputLines.push_back(std::string(singles[i].key) + "=" + singles[i].value);
					singles[i].replaced = true;
				}
				matched = true;
				break;
			}
		}
		if (!matched) outputLines.push_back(line);
	}

	while (!outputLines.empty() && Trim(outputLines.back()).empty()) outputLines.pop_back();

	for (size_t i = 0; i < singles.size(); ++i) {
		if (!singles[i].replaced) {
			outputLines.push_back(std::string(singles[i].key) + "=" + singles[i].value);
		}
	}

	// generated keys
	for (int i = 0; i < NUM_SENSORS; ++i) {
		sprintf_s(tmp, sizeof(tmp), "SensorName%d=%s", i + 1, s.sensors[i].name);
		outputLines.push_back(tmp);
	}
	for (int i = 0; i < NUM_SENSORS; ++i) {
		sprintf_s(tmp, sizeof(tmp), "SensorOffset%d=%d %d %d", i + 1,
			s.sensors[i].offset, s.sensors[i].minTemp, s.sensors[i].maxTemp);
		outputLines.push_back(tmp);
	}
	for (int i = 0; i < s.levelCount1; ++i) {
		sprintf_s(tmp, sizeof(tmp), "Level=%d %d %d %d",
			s.levels1[i].temp, s.levels1[i].fan, s.levels1[i].hystUp, s.levels1[i].hystDown);
		outputLines.push_back(tmp);
	}
	if (s.profile2Enabled && s.levelCount2 > 0) {
		for (int i = 0; i < s.levelCount2; ++i) {
			sprintf_s(tmp, sizeof(tmp), "Level2=%d %d %d %d",
				s.levels2[i].temp, s.levels2[i].fan, s.levels2[i].hystUp, s.levels2[i].hystDown);
			outputLines.push_back(tmp);
		}
	}
	for (int i = 0; i < NUM_HOTKEYS; ++i) {
		if (s.hotkeys[i].method > 0 && s.hotkeys[i].key != 0) {
			char keyBuf[8];
			FormatHotkeyToken(s.hotkeys[i].key, keyBuf, sizeof(keyBuf));
			if (keyBuf[0] != '\0') {
				sprintf_s(tmp, sizeof(tmp), "%s=%d %s", kHotkeyNames[i], s.hotkeys[i].method, keyBuf);
				outputLines.push_back(tmp);
			}
		}
	}

	// write via temp file
	std::string tmpPath = std::string(path) + ".tmp";
	std::ofstream out(tmpPath.c_str(), std::ios::binary | std::ios::trunc);
	if (!out.is_open()) {
		if (error) *error = "Cannot create temporary configuration file.";
		return false;
	}
	const char* eol = useCrLf ? "\r\n" : "\n";
	for (size_t i = 0; i < outputLines.size(); ++i) {
		out << outputLines[i] << eol;
	}
	out.close();
	if (!out.good()) {
		DeleteFileA(tmpPath.c_str());
		if (error) *error = "Cannot write temporary configuration file.";
		return false;
	}

	if (!MoveFileExA(tmpPath.c_str(), path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		DWORD err = ::GetLastError();
		DeleteFileA(tmpPath.c_str());
		if (error) {
			sprintf_s(labelBuf, sizeof(labelBuf), "Cannot replace configuration file (error %lu).", err);
			*error = labelBuf;
		}
		return false;
	}
	return true;
}

// ------------------------------------------------------------------
// common control helpers
// ------------------------------------------------------------------
void ShowSettingsError(HWND h, const char* text) {
	MessageBoxA(h, text, "TPFanControl Settings", MB_OK | MB_ICONWARNING);
}

bool RequireIntRange(HWND h, int id, const char* name, int minV, int maxV, int* out) {
	BOOL ok = FALSE;
	int v = (int)GetDlgItemInt(h, id, &ok, TRUE);
	if (!ok || v < minV || v > maxV) {
		char msg[256];
		sprintf_s(msg, sizeof(msg), "%s must be a number between %d and %d.", name, minV, maxV);
		ShowSettingsError(h, msg);
		::SetFocus(::GetDlgItem(h, id));
		return false;
	}
	*out = v;
	return true;
}

int GetCheck(HWND h, int id) {
	return (::IsDlgButtonChecked(h, id) == BST_CHECKED) ? 1 : 0;
}

void SetCheck(HWND h, int id, int value) {
	::CheckDlgButton(h, id, value ? BST_CHECKED : BST_UNCHECKED);
}

void FillCombo(HWND h, int id, const char* const* items, int count, int sel) {
	::SendDlgItemMessageA(h, id, CB_RESETCONTENT, 0, 0);
	for (int i = 0; i < count; ++i) {
		::SendDlgItemMessageA(h, id, CB_ADDSTRING, 0, (LPARAM)items[i]);
	}
	if (sel < 0 || sel >= count) sel = 0;
	::SendDlgItemMessageA(h, id, CB_SETCURSEL, sel, 0);
}

void GetTrimmedText(HWND h, int id, char* buf, int bufSize) {
	if (bufSize <= 0) return;
	::GetDlgItemTextA(h, id, buf, bufSize);
	char* p = buf;
	while (*p == ' ' || *p == '\t') ++p;
	if (p != buf) memmove(buf, p, strlen(p) + 1);
	size_t len = strlen(buf);
	while (len > 0 && (buf[len - 1] == ' ' || buf[len - 1] == '\t')) buf[--len] = '\0';
}

SettingsContext* PageContext(HWND hwndDlg) {
	return (SettingsContext*)::GetWindowLongPtr(hwndDlg, DWLP_USER);
}

// ------------------------------------------------------------------
// Windows logon task (PawnIO requires administrator rights)
// ------------------------------------------------------------------
enum class StartupOperation { Query, Enable, Disable };

_COM_SMARTPTR_TYPEDEF(ITaskService, __uuidof(ITaskService));
_COM_SMARTPTR_TYPEDEF(ITaskFolder, __uuidof(ITaskFolder));
_COM_SMARTPTR_TYPEDEF(IRegisteredTask, __uuidof(IRegisteredTask));

struct StartupComApartment {
	HRESULT result = ::CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	~StartupComApartment() {
		if (SUCCEEDED(result)) ::CoUninitialize();
	}
};

HRESULT GetStartupUserSid(std::wstring& sid) {
	HANDLE token;
	if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token))
		return HRESULT_FROM_WIN32(::GetLastError());

	alignas(TOKEN_USER) BYTE buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
	DWORD size;
	BOOL ok = ::GetTokenInformation(token, TokenUser, buffer, sizeof(buffer), &size);
	HRESULT hr = ok ? S_OK : HRESULT_FROM_WIN32(::GetLastError());
	::CloseHandle(token);
	if (FAILED(hr)) return hr;

	LPWSTR text;
	if (!::ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid, &text))
		return HRESULT_FROM_WIN32(::GetLastError());
	std::unique_ptr<wchar_t, decltype(&::LocalFree)> ownedText(text, ::LocalFree);
	sid = ownedText.get();
	return S_OK;
}

void AppendTaskPath(std::wstring& xml, const std::wstring& path) {
	// '&' is the only XML markup character allowed in a Windows file name.
	for (wchar_t ch : path) {
		if (ch == L'&') xml += L"&amp;";
		else xml += ch;
	}
}

// Query returns S_OK for an enabled task, S_FALSE for a missing or disabled task.
HRESULT UpdateStartupTask(StartupOperation operation) {
	StartupComApartment apartment;
	if (FAILED(apartment.result) && apartment.result != RPC_E_CHANGED_MODE)
		return apartment.result;

	try {
		std::wstring sid;
		HRESULT hr = GetStartupUserSid(sid);
		if (FAILED(hr)) return hr;

		const _bstr_t taskName((L"TPFanControl Logon - " + sid).c_str());
		const VARIANT empty = {};
		ITaskServicePtr scheduler;
		hr = scheduler.CreateInstance(__uuidof(TaskScheduler), NULL, CLSCTX_INPROC_SERVER);
		if (FAILED(hr)) return hr;
		hr = scheduler->Connect(empty, empty, empty, empty);
		if (FAILED(hr)) return hr;
		ITaskFolderPtr root;
		hr = scheduler->GetFolder(_bstr_t(L"\\"), &root);
		if (FAILED(hr)) return hr;

		IRegisteredTaskPtr task;
		if (operation == StartupOperation::Query) {
			hr = root->GetTask(taskName, &task);
			if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) return S_FALSE;
			if (FAILED(hr)) return hr;
			VARIANT_BOOL enabled;
			hr = task->get_Enabled(&enabled);
			if (FAILED(hr)) return hr;
			return enabled == VARIANT_TRUE ? S_OK : S_FALSE;
		}
		if (operation == StartupOperation::Disable) {
			hr = root->DeleteTask(taskName, 0);
			return hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ? S_OK : hr;
		}

		wchar_t exePath[MAX_PATH];
		DWORD length = ::GetModuleFileNameW(NULL, exePath, _countof(exePath));
		if (!length) return HRESULT_FROM_WIN32(::GetLastError());
		if (length == _countof(exePath)) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
		const std::wstring exe(exePath, length);
		std::wstring xml =
			L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
			L"<Triggers><LogonTrigger><UserId>" + sid +
			L"</UserId></LogonTrigger></Triggers>"
			L"<Principals><Principal id=\"User\"><UserId>" + sid +
			L"</UserId><LogonType>InteractiveToken</LogonType>"
			L"<RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
			L"<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
			L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
			L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit></Settings>"
			L"<Actions Context=\"User\"><Exec><Command>";
		AppendTaskPath(xml, exe);
		xml += L"</Command><WorkingDirectory>";
		AppendTaskPath(xml, exe.substr(0, exe.find_last_of(L'\\') + 1));
		xml += L"</WorkingDirectory></Exec></Actions></Task>";
		return root->RegisterTask(taskName, _bstr_t(xml.c_str()), TASK_CREATE_OR_UPDATE,
			empty, empty, TASK_LOGON_INTERACTIVE_TOKEN, empty, &task);
	}
	catch (const _com_error& error) {
		return error.Error();
	}
}

// ------------------------------------------------------------------
// General page
// ------------------------------------------------------------------
const char* const kActiveItems[] = {
	"0 - Monitor only", "1 - BIOS mode", "2 - Smart mode", "3 - Manual mode"
};
const char* const kPriorityItems[] = {
	"0 - Idle", "1 - Below normal", "2 - Normal", "3 - Above normal", "4 - High", "5 - Realtime"
};

void InitGeneralPage(SettingsContext* ctx, HWND h) {
	SettingsState* s = &ctx->state;
	FillCombo(h, IDC_SET_ACTIVE, kActiveItems, 4, s->active);
	FillCombo(h, IDC_SET_PRIORITY, kPriorityItems, 6, s->processPriority);
	::SetDlgItemInt(h, IDC_SET_CYCLE, (UINT)s->cycle, TRUE);
	::SetDlgItemInt(h, IDC_SET_MAXREADERR, (UINT)s->maxReadErrors, TRUE);
	::SetDlgItemInt(h, IDC_SET_MANFAN, (UINT)s->manFanSpeed, TRUE);
	::SetDlgItemInt(h, IDC_SET_MANEXIT, (UINT)s->manModeExit, TRUE);
	::SetDlgItemInt(h, IDC_SET_BEEPFREQ, (UINT)s->fanBeepFreq, TRUE);
	::SetDlgItemInt(h, IDC_SET_BEEPDUR, (UINT)s->fanBeepDur, TRUE);
	::SetDlgItemInt(h, IDC_SET_FANLOWBYTE, (UINT)s->fanSpeedLowByte, TRUE);
	SetCheck(h, IDC_SET_USETWR, s->useTWR);

	const HRESULT hr = UpdateStartupTask(StartupOperation::Query);
	ctx->startupEnabled = hr == S_OK;
	SetCheck(h, IDC_SET_WINDOWS_STARTUP, ctx->startupEnabled);
	if (FAILED(hr)) {
		::EnableWindow(::GetDlgItem(h, IDC_SET_WINDOWS_STARTUP), FALSE);
		::SetDlgItemTextA(h, IDC_SET_WINDOWS_STARTUP, "Windows startup unavailable");
	}
}

bool ApplyGeneralPage(SettingsContext* ctx, HWND h) {
	SettingsState* s = &ctx->state;
	int sel = (int)::SendDlgItemMessageA(h, IDC_SET_ACTIVE, CB_GETCURSEL, 0, 0);
	if (sel == CB_ERR || sel < 0 || sel > 3) {
		ShowSettingsError(h, "Select a valid startup mode.");
		return false;
	}
	s->active = sel;

	sel = (int)::SendDlgItemMessageA(h, IDC_SET_PRIORITY, CB_GETCURSEL, 0, 0);
	if (sel == CB_ERR || sel < 0 || sel > 5) {
		ShowSettingsError(h, "Select a valid process priority.");
		return false;
	}
	s->processPriority = sel;

	if (!RequireIntRange(h, IDC_SET_CYCLE, "Refresh cycle", 1, 3600, &s->cycle)) return false;
	if (!RequireIntRange(h, IDC_SET_MAXREADERR, "Max read errors", 0, 10000, &s->maxReadErrors)) return false;
	if (!RequireIntRange(h, IDC_SET_MANFAN, "Manual fan speed", 0, 255, &s->manFanSpeed)) return false;
	if (!RequireIntRange(h, IDC_SET_MANEXIT, "Manual exit temperature", 0, 300, &s->manModeExit)) return false;
	if (!RequireIntRange(h, IDC_SET_BEEPFREQ, "Fan beep frequency", 0, 5000, &s->fanBeepFreq)) return false;
	if (!RequireIntRange(h, IDC_SET_BEEPDUR, "Fan beep duration", 0, 5000, &s->fanBeepDur)) return false;
	if (!RequireIntRange(h, IDC_SET_FANLOWBYTE, "Fan speed low byte", 0, 254, &s->fanSpeedLowByte)) return false;
	s->useTWR = GetCheck(h, IDC_SET_USETWR);
	ctx->startupRequested = GetCheck(h, IDC_SET_WINDOWS_STARTUP) != 0;
	return true;
}

INT_PTR CALLBACK GeneralPageProc(HWND hwndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	if (uMsg == WM_INITDIALOG) {
		SettingsContext* ctx = (SettingsContext*)((PROPSHEETPAGE*)lParam)->lParam;
		::SetWindowLongPtr(hwndDlg, DWLP_USER, (LONG_PTR)ctx);
		ctx->pageGeneral = hwndDlg;
		InitGeneralPage(ctx, hwndDlg);
		return TRUE;
	}
	if (uMsg == WM_NOTIFY) {
		NMHDR* nm = (NMHDR*)lParam;
		if (nm->code == PSN_APPLY) {
			SettingsContext* ctx = PageContext(hwndDlg);
			bool ok = ApplyGeneralPage(ctx, hwndDlg);
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, ok ? PSNRET_NOERROR : PSNRET_INVALID_NOCHANGEPAGE);
			return TRUE;
		}
		if (nm->code == PSN_SETACTIVE) {
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, 0);
			return TRUE;
		}
	}
	(void)wParam;
	return FALSE;
}

// ------------------------------------------------------------------
// Smart Fan page
// ------------------------------------------------------------------
LevelEntry* GetProfileLevels(SettingsContext* ctx, int profile, int** count) {
	if (profile == 1) {
		*count = &ctx->state.levelCount2;
		return ctx->state.levels2;
	}
	*count = &ctx->state.levelCount1;
	return ctx->state.levels1;
}

char* GetProfileLabel(SettingsContext* ctx, int profile) {
	return (profile == 1) ? ctx->state.menuLabel2 : ctx->state.menuLabel1;
}

void SetProfileLabel(SettingsContext* ctx, int profile, const char* text) {
	char buf[32];
	strncpy_s(buf, sizeof(buf), text, _TRUNCATE);
	CopyString(GetProfileLabel(ctx, profile), sizeof(ctx->state.menuLabel1), buf);
}

void FormatLevelItem(char* buf, size_t bufSize, const LevelEntry& e) {
	sprintf_s(buf, bufSize, "Temp %d  Fan %d  Hyst %d/%d", e.temp, e.fan, e.hystUp, e.hystDown);
}

void RefreshSmartList(SettingsContext* ctx, HWND h) {
	HWND lb = ::GetDlgItem(h, IDC_SET_LEVEL_LIST);
	::SendMessageA(lb, LB_RESETCONTENT, 0, 0);
	int* count = NULL;
	LevelEntry* levels = GetProfileLevels(ctx, ctx->smartProfile, &count);
	for (int i = 0; i < *count; ++i) {
		char buf[96];
		FormatLevelItem(buf, sizeof(buf), levels[i]);
		::SendMessageA(lb, LB_ADDSTRING, 0, (LPARAM)buf);
	}
	if (ctx->selectedLevel >= 0 && ctx->selectedLevel < *count) {
		::SendMessageA(lb, LB_SETCURSEL, (WPARAM)ctx->selectedLevel, 0);
	}
	else {
		ctx->selectedLevel = -1;
	}
}

void LoadLevelFields(SettingsContext* ctx, HWND h) {
	int* count = NULL;
	LevelEntry* levels = GetProfileLevels(ctx, ctx->smartProfile, &count);
	if (ctx->selectedLevel >= 0 && ctx->selectedLevel < *count) {
		const LevelEntry& e = levels[ctx->selectedLevel];
		::SetDlgItemInt(h, IDC_SET_LVL_TEMP, (UINT)e.temp, TRUE);
		::SetDlgItemInt(h, IDC_SET_LVL_FAN, (UINT)e.fan, TRUE);
		::SetDlgItemInt(h, IDC_SET_LVL_UP, (UINT)e.hystUp, TRUE);
		::SetDlgItemInt(h, IDC_SET_LVL_DOWN, (UINT)e.hystDown, TRUE);
	}
	else {
		::SetDlgItemTextA(h, IDC_SET_LVL_TEMP, "");
		::SetDlgItemTextA(h, IDC_SET_LVL_FAN, "");
		::SetDlgItemTextA(h, IDC_SET_LVL_UP, "");
		::SetDlgItemTextA(h, IDC_SET_LVL_DOWN, "");
	}
}

bool ReadLevelFields(HWND h, LevelEntry* e) {
	e->temp = e->fan = e->hystUp = e->hystDown = 0;
	if (!RequireIntRange(h, IDC_SET_LVL_TEMP, "Temperature", 0, 300, &e->temp)) return false;
	if (!RequireIntRange(h, IDC_SET_LVL_FAN, "Fan speed", 0, 255, &e->fan)) return false;
	if (!RequireIntRange(h, IDC_SET_LVL_UP, "Hysteresis up", 0, 100, &e->hystUp)) return false;
	if (!RequireIntRange(h, IDC_SET_LVL_DOWN, "Hysteresis down", 0, 100, &e->hystDown)) return false;
	return true;
}

void InitSmartPage(SettingsContext* ctx, HWND h) {
	SettingsState* s = &ctx->state;
	SetCheck(h, IDC_SET_SM2_ENABLE, s->profile2Enabled);
	static const char* kProfiles[] = { "Smart Mode 1", "Smart Mode 2" };
	FillCombo(h, IDC_SET_PROFILE, kProfiles, 2, ctx->smartProfile);
	::SetDlgItemTextA(h, IDC_SET_SM_NAME, GetProfileLabel(ctx, ctx->smartProfile));
	RefreshSmartList(ctx, h);
	LoadLevelFields(ctx, h);
}

bool AddLevel(SettingsContext* ctx, HWND h) {
	LevelEntry e;
	if (!ReadLevelFields(h, &e)) return false;
	int* count = NULL;
	LevelEntry* levels = GetProfileLevels(ctx, ctx->smartProfile, &count);
	for (int i = 0; i < *count; ++i) {
		if (levels[i].temp == e.temp) {
			ShowSettingsError(h, "A level with this temperature already exists. Select it and press Update.");
			return false;
		}
	}
	if (*count >= MAX_SETTINGS_LEVELS) {
		ShowSettingsError(h, "Too many levels in this profile.");
		return false;
	}
	int pos = 0;
	while (pos < *count && levels[pos].temp < e.temp) ++pos;
	for (int i = *count; i > pos; --i) levels[i] = levels[i - 1];
	levels[pos] = e;
	(*count)++;
	ctx->selectedLevel = pos;
	RefreshSmartList(ctx, h);
	LoadLevelFields(ctx, h);
	return true;
}

bool UpdateLevel(SettingsContext* ctx, HWND h) {
	if (ctx->selectedLevel < 0) {
		ShowSettingsError(h, "Select a level in the list first.");
		return false;
	}
	LevelEntry e;
	if (!ReadLevelFields(h, &e)) return false;
	int* count = NULL;
	LevelEntry* levels = GetProfileLevels(ctx, ctx->smartProfile, &count);
	int sel = ctx->selectedLevel;
	if (sel >= *count) return false;
	for (int i = 0; i < *count; ++i) {
		if (i != sel && levels[i].temp == e.temp) {
			ShowSettingsError(h, "Another level already uses this temperature.");
			return false;
		}
	}
	if (sel < *count - 1) {
		memmove(&levels[sel], &levels[sel + 1], (size_t)(*count - sel - 1) * sizeof(LevelEntry));
	}
	(*count)--;
	int pos = 0;
	while (pos < *count && levels[pos].temp < e.temp) ++pos;
	for (int i = *count; i > pos; --i) levels[i] = levels[i - 1];
	levels[pos] = e;
	(*count)++;
	ctx->selectedLevel = pos;
	RefreshSmartList(ctx, h);
	LoadLevelFields(ctx, h);
	return true;
}

bool DeleteLevel(SettingsContext* ctx, HWND h) {
	if (ctx->selectedLevel < 0) {
		ShowSettingsError(h, "Select a level in the list first.");
		return false;
	}
	int* count = NULL;
	LevelEntry* levels = GetProfileLevels(ctx, ctx->smartProfile, &count);
	int sel = ctx->selectedLevel;
	if (sel >= *count) return false;
	if (sel < *count - 1) {
		memmove(&levels[sel], &levels[sel + 1], (size_t)(*count - sel - 1) * sizeof(LevelEntry));
	}
	(*count)--;
	if (ctx->selectedLevel >= *count) ctx->selectedLevel = *count - 1;
	RefreshSmartList(ctx, h);
	LoadLevelFields(ctx, h);
	return true;
}

bool ApplySmartPage(SettingsContext* ctx, HWND h) {
	SettingsState* s = &ctx->state;
	s->profile2Enabled = GetCheck(h, IDC_SET_SM2_ENABLE);

	char name[64];
	GetTrimmedText(h, IDC_SET_SM_NAME, name, sizeof(name));
	if (name[0] == '\0') {
		ShowSettingsError(h, "Profile name must not be empty.");
		return false;
	}
	if (strchr(name, '/') != NULL) {
		ShowSettingsError(h, "Profile name must not contain '/'.");
		return false;
	}
	if (strlen(name) > 31) {
		ShowSettingsError(h, "Profile name must be at most 31 characters long.");
		return false;
	}
	SetProfileLabel(ctx, ctx->smartProfile, name);

	if (s->menuLabel1[0] == '\0' || s->menuLabel2[0] == '\0') {
		ShowSettingsError(h, "Both Smart profile names must not be empty.");
		return false;
	}
	if (strchr(s->menuLabel1, '/') != NULL || strchr(s->menuLabel2, '/') != NULL) {
		ShowSettingsError(h, "Profile names must not contain '/'.");
		return false;
	}

	if (s->levelCount1 < 1) {
		ShowSettingsError(h, "Smart Mode 1 needs at least one level.");
		return false;
	}
	if (s->profile2Enabled) {
		if (s->levelCount2 < 1) {
			ShowSettingsError(h, "Smart Mode 2 is enabled but has no levels.");
			return false;
		}
		if (s->levels2[0].temp <= 0) {
			ShowSettingsError(h, "Smart Mode 2 lowest temperature must be greater than 0.");
			return false;
		}
	}
	return true;
}

INT_PTR CALLBACK SmartPageProc(HWND hwndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	SettingsContext* ctx = PageContext(hwndDlg);
	switch (uMsg) {
	case WM_INITDIALOG:
		ctx = (SettingsContext*)((PROPSHEETPAGE*)lParam)->lParam;
		::SetWindowLongPtr(hwndDlg, DWLP_USER, (LONG_PTR)ctx);
		ctx->pageSmart = hwndDlg;
		InitSmartPage(ctx, hwndDlg);
		return TRUE;

	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		case IDC_SET_PROFILE:
			if (HIWORD(wParam) == CBN_SELCHANGE && ctx) {
				int newSel = (int)::SendDlgItemMessageA(hwndDlg, IDC_SET_PROFILE, CB_GETCURSEL, 0, 0);
				if (newSel >= 0 && newSel <= 1 && newSel != ctx->smartProfile) {
					char name[64];
					GetTrimmedText(hwndDlg, IDC_SET_SM_NAME, name, sizeof(name));
					SetProfileLabel(ctx, ctx->smartProfile, name);
					ctx->smartProfile = newSel;
					ctx->selectedLevel = -1;
					::SetDlgItemTextA(hwndDlg, IDC_SET_SM_NAME, GetProfileLabel(ctx, newSel));
					RefreshSmartList(ctx, hwndDlg);
					LoadLevelFields(ctx, hwndDlg);
				}
				return TRUE;
			}
			break;

		case IDC_SET_LEVEL_LIST:
			if (HIWORD(wParam) == LBN_SELCHANGE && ctx) {
				ctx->selectedLevel = (int)::SendDlgItemMessageA(hwndDlg, IDC_SET_LEVEL_LIST, LB_GETCURSEL, 0, 0);
				LoadLevelFields(ctx, hwndDlg);
				return TRUE;
			}
			break;

		case IDC_SET_LVL_ADD:
		case IDC_SET_LVL_UPDATE:
		case IDC_SET_LVL_DELETE:
			if (!ctx) break;
			if (ctx->smartProfile == 1 && !GetCheck(hwndDlg, IDC_SET_SM2_ENABLE)) {
				ShowSettingsError(hwndDlg, "Enable Smart Mode 2 before editing its levels.");
				return TRUE;
			}
			if (LOWORD(wParam) == IDC_SET_LVL_ADD) AddLevel(ctx, hwndDlg);
			else if (LOWORD(wParam) == IDC_SET_LVL_UPDATE) UpdateLevel(ctx, hwndDlg);
			else DeleteLevel(ctx, hwndDlg);
			return TRUE;

		default:
			break;
		}
		break;

	case WM_NOTIFY: {
		NMHDR* nm = (NMHDR*)lParam;
		if (nm->code == PSN_APPLY) {
			bool ok = ctx ? ApplySmartPage(ctx, hwndDlg) : false;
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, ok ? PSNRET_NOERROR : PSNRET_INVALID_NOCHANGEPAGE);
			return TRUE;
		}
		if (nm->code == PSN_SETACTIVE) {
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, 0);
			return TRUE;
		}
		break;
	}
	default:
		break;
	}
	return FALSE;
}

// ------------------------------------------------------------------
// Sensors page
// ------------------------------------------------------------------
void FormatSensorItem(char* buf, size_t bufSize, int index, const SensorEntry& e) {
	sprintf_s(buf, bufSize, "%2d  %-3s  off=%d  [%d,%d]", index + 1, e.name, e.offset, e.minTemp, e.maxTemp);
}

void RefreshSensorList(SettingsContext* ctx, HWND h) {
	HWND lb = ::GetDlgItem(h, IDC_SET_SENSOR_LIST);
	::SendMessageA(lb, LB_RESETCONTENT, 0, 0);
	for (int i = 0; i < NUM_SENSORS; ++i) {
		char buf[96];
		FormatSensorItem(buf, sizeof(buf), i, ctx->state.sensors[i]);
		::SendMessageA(lb, LB_ADDSTRING, 0, (LPARAM)buf);
	}
	if (ctx->sensorIndex < 0 || ctx->sensorIndex >= NUM_SENSORS) ctx->sensorIndex = 0;
	::SendMessageA(lb, LB_SETCURSEL, (WPARAM)ctx->sensorIndex, 0);
}

void LoadSensorFields(SettingsContext* ctx, HWND h) {
	if (ctx->sensorIndex < 0 || ctx->sensorIndex >= NUM_SENSORS) return;
	const SensorEntry& e = ctx->state.sensors[ctx->sensorIndex];
	::SetDlgItemTextA(h, IDC_SET_SENSOR_NAME, e.name);
	::SetDlgItemInt(h, IDC_SET_SENSOR_OFFSET, (UINT)e.offset, TRUE);
	::SetDlgItemInt(h, IDC_SET_SENSOR_MIN, (UINT)e.minTemp, TRUE);
	::SetDlgItemInt(h, IDC_SET_SENSOR_MAX, (UINT)e.maxTemp, TRUE);
}

bool UpdateSensorFromFields(SettingsContext* ctx, HWND h) {
	int sel = (int)::SendDlgItemMessageA(h, IDC_SET_SENSOR_LIST, LB_GETCURSEL, 0, 0);
	if (sel == LB_ERR || sel < 0 || sel >= NUM_SENSORS) sel = ctx->sensorIndex;
	if (sel < 0 || sel >= NUM_SENSORS) return true;

	char name[32];
	GetTrimmedText(h, IDC_SET_SENSOR_NAME, name, sizeof(name));
	if (name[0] == '\0' || strlen(name) > 3) {
		ShowSettingsError(h, "Sensor name must contain 1 to 3 characters.");
		return false;
	}
	for (size_t i = 0; name[i]; ++i) {
		char c = name[i];
		if (!isalnum((unsigned char)c)) {
			ShowSettingsError(h, "Sensor name may contain only letters and digits.");
			return false;
		}
		name[i] = (char)tolower((unsigned char)c);
	}

	int off = 0, mn = 0, mx = 0;
	if (!RequireIntRange(h, IDC_SET_SENSOR_OFFSET, "Sensor offset", -100, 100, &off)) return false;
	if (!RequireIntRange(h, IDC_SET_SENSOR_MIN, "Sensor range min", -1, 300, &mn)) return false;
	if (!RequireIntRange(h, IDC_SET_SENSOR_MAX, "Sensor range max", -1, 300, &mx)) return false;
	if (mn >= 0 && mx >= 0 && mn > mx) {
		ShowSettingsError(h, "Sensor range min must not be greater than range max.");
		return false;
	}

	SensorEntry& e = ctx->state.sensors[sel];
	CopyString(e.name, sizeof(e.name), name);
	e.offset = off;
	e.minTemp = mn;
	e.maxTemp = mx;
	ctx->sensorIndex = sel;
	RefreshSensorList(ctx, h);
	LoadSensorFields(ctx, h);
	return true;
}

void InitSensorsPage(SettingsContext* ctx, HWND h) {
	RefreshSensorList(ctx, h);
	LoadSensorFields(ctx, h);
	::SetDlgItemTextA(h, IDC_SET_IGNORE, ctx->state.ignoreSensors);
	SetCheck(h, IDC_SET_SHOWBIASED, ctx->state.showBiasedTemps);
	SetCheck(h, IDC_SET_SHOWALL, ctx->state.showAll);
	SetCheck(h, IDC_SET_NOEXTSENSOR, ctx->state.noExtSensor);
	SetCheck(h, IDC_SET_BLUETOOTHEDR, ctx->state.bluetoothEdr);
}

bool ApplySensorsPage(SettingsContext* ctx, HWND h) {
	SettingsState* s = &ctx->state;
	if (!UpdateSensorFromFields(ctx, h)) return false;

	char raw[512];
	::GetDlgItemTextA(h, IDC_SET_IGNORE, raw, sizeof(raw));
	std::string ig;
	for (size_t i = 0; raw[i]; ++i) {
		char c = raw[i];
		if (c != ' ' && c != '\t' && c != '\r' && c != '\n') ig.push_back(c);
	}
	if (ig.size() > 255) {
		ShowSettingsError(h, "IgnoreSensors list is too long (max 255 characters).");
		return false;
	}
	CopyString(s->ignoreSensors, sizeof(s->ignoreSensors), ig);

	s->showBiasedTemps = GetCheck(h, IDC_SET_SHOWBIASED);
	s->showAll = GetCheck(h, IDC_SET_SHOWALL);
	s->noExtSensor = GetCheck(h, IDC_SET_NOEXTSENSOR);
	s->bluetoothEdr = GetCheck(h, IDC_SET_BLUETOOTHEDR);
	return true;
}

INT_PTR CALLBACK SensorsPageProc(HWND hwndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	SettingsContext* ctx = PageContext(hwndDlg);
	switch (uMsg) {
	case WM_INITDIALOG:
		ctx = (SettingsContext*)((PROPSHEETPAGE*)lParam)->lParam;
		::SetWindowLongPtr(hwndDlg, DWLP_USER, (LONG_PTR)ctx);
		ctx->pageSensors = hwndDlg;
		InitSensorsPage(ctx, hwndDlg);
		return TRUE;

	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		case IDC_SET_SENSOR_LIST:
			if (HIWORD(wParam) == LBN_SELCHANGE && ctx) {
				ctx->sensorIndex = (int)::SendDlgItemMessageA(hwndDlg, IDC_SET_SENSOR_LIST, LB_GETCURSEL, 0, 0);
				LoadSensorFields(ctx, hwndDlg);
				return TRUE;
			}
			break;
		case IDC_SET_SENSOR_UPDATE:
			if (ctx) { UpdateSensorFromFields(ctx, hwndDlg); return TRUE; }
			break;
		default:
			break;
		}
		break;

	case WM_NOTIFY: {
		NMHDR* nm = (NMHDR*)lParam;
		if (nm->code == PSN_APPLY) {
			bool ok = ctx ? ApplySensorsPage(ctx, hwndDlg) : false;
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, ok ? PSNRET_NOERROR : PSNRET_INVALID_NOCHANGEPAGE);
			return TRUE;
		}
		if (nm->code == PSN_SETACTIVE) {
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, 0);
			return TRUE;
		}
		break;
	}
	default:
		break;
	}
	return FALSE;
}

// ------------------------------------------------------------------
// Interface page
// ------------------------------------------------------------------
void InitInterfacePage(SettingsContext* ctx, HWND h) {
	SettingsState* s = &ctx->state;
	SetCheck(h, IDC_SET_STARTMIN, s->startMinimized);
	SetCheck(h, IDC_SET_STAYONTOP, s->stayOnTop);
	SetCheck(h, IDC_SET_SLIM, s->slimDialog);
	SetCheck(h, IDC_SET_NOBALLONS, s->noBallons);
	SetCheck(h, IDC_SET_NOWAITMSG, s->noWaitMessage);
	SetCheck(h, IDC_SET_SHOWTEMPICON, s->showTempIcon);
	SetCheck(h, IDC_SET_TRAY_SENSOR_MAX, s->showTraySensorMax);
	SetCheck(h, IDC_SET_ICONCOLORFAN, s->iconColorFan);
	SetCheck(h, IDC_SET_LEV64NORM, s->lev64Norm);
	SetCheck(h, IDC_SET_LOG2FILE, s->log2File);
	SetCheck(h, IDC_SET_LOG2CSV, s->log2Csv);
	::SetDlgItemInt(h, IDC_SET_ICONLEVEL1, (UINT)s->iconLevels[0], TRUE);
	::SetDlgItemInt(h, IDC_SET_ICONLEVEL2, (UINT)s->iconLevels[1], TRUE);
	::SetDlgItemInt(h, IDC_SET_ICONLEVEL3, (UINT)s->iconLevels[2], TRUE);
	::SetDlgItemInt(h, IDC_SET_ICONCYCLE, (UINT)s->iconCycle, TRUE);
	::SetDlgItemInt(h, IDC_SET_REICCYCLE, (UINT)s->reIcCycle, TRUE);
	::SetDlgItemInt(h, IDC_SET_ICONFONTSIZE, (UINT)s->iconFontSize, TRUE);
	::SetDlgItemInt(h, IDC_SET_SECWINUPTIME, (UINT)s->secWinUptime, TRUE);
	::SetDlgItemInt(h, IDC_SET_SECSTARTDELAY, (UINT)s->secStartDelay, TRUE);
}

bool ApplyInterfacePage(SettingsContext* ctx, HWND h) {
	SettingsState* s = &ctx->state;
	if (!RequireIntRange(h, IDC_SET_ICONLEVEL1, "Yellow icon level", 0, 300, &s->iconLevels[0])) return false;
	if (!RequireIntRange(h, IDC_SET_ICONLEVEL2, "Orange icon level", 0, 300, &s->iconLevels[1])) return false;
	if (!RequireIntRange(h, IDC_SET_ICONLEVEL3, "Red icon level", 0, 300, &s->iconLevels[2])) return false;
	if (!RequireIntRange(h, IDC_SET_ICONCYCLE, "Icon cycle", 1, 59, &s->iconCycle)) return false;
	if (!RequireIntRange(h, IDC_SET_REICCYCLE, "Icon refresh cycle", 0, 86400, &s->reIcCycle)) return false;
	if (!RequireIntRange(h, IDC_SET_ICONFONTSIZE, "Icon font size", 4, 32, &s->iconFontSize)) return false;
	if (!RequireIntRange(h, IDC_SET_SECWINUPTIME, "Uptime window", 0, 86400, &s->secWinUptime)) return false;
	if (!RequireIntRange(h, IDC_SET_SECSTARTDELAY, "Start delay", 0, 86400, &s->secStartDelay)) return false;

	s->startMinimized = GetCheck(h, IDC_SET_STARTMIN);
	s->stayOnTop = GetCheck(h, IDC_SET_STAYONTOP);
	s->slimDialog = GetCheck(h, IDC_SET_SLIM);
	s->noBallons = GetCheck(h, IDC_SET_NOBALLONS);
	s->noWaitMessage = GetCheck(h, IDC_SET_NOWAITMSG);
	s->showTempIcon = GetCheck(h, IDC_SET_SHOWTEMPICON);
	s->showTraySensorMax = GetCheck(h, IDC_SET_TRAY_SENSOR_MAX);
	s->iconColorFan = GetCheck(h, IDC_SET_ICONCOLORFAN);
	s->lev64Norm = GetCheck(h, IDC_SET_LEV64NORM);
	s->log2File = GetCheck(h, IDC_SET_LOG2FILE);
	s->log2Csv = GetCheck(h, IDC_SET_LOG2CSV);
	return true;
}

INT_PTR CALLBACK InterfacePageProc(HWND hwndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	if (uMsg == WM_INITDIALOG) {
		SettingsContext* ctx = (SettingsContext*)((PROPSHEETPAGE*)lParam)->lParam;
		::SetWindowLongPtr(hwndDlg, DWLP_USER, (LONG_PTR)ctx);
		ctx->pageInterface = hwndDlg;
		InitInterfacePage(ctx, hwndDlg);
		return TRUE;
	}
	if (uMsg == WM_NOTIFY) {
		NMHDR* nm = (NMHDR*)lParam;
		if (nm->code == PSN_APPLY) {
			SettingsContext* ctx = PageContext(hwndDlg);
			bool ok = ApplyInterfacePage(ctx, hwndDlg);
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, ok ? PSNRET_NOERROR : PSNRET_INVALID_NOCHANGEPAGE);
			return TRUE;
		}
		if (nm->code == PSN_SETACTIVE) {
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, 0);
			return TRUE;
		}
	}
	(void)wParam;
	return FALSE;
}

// ------------------------------------------------------------------
// Hotkeys page
// ------------------------------------------------------------------
const char* const kModifierItems[] = {
	"0 - None", "1 - Alt", "2 - Ctrl", "3 - Ctrl+Alt", "4 - Shift",
	"5 - Shift+Alt", "6 - Ctrl+Shift", "7 - Ctrl+Alt+Shift",
	"8 - Win", "9 - Win+Alt"
};

const char* const kHotkeyLabels[NUM_HOTKEYS] = {
	"BIOS mode", "Smart mode", "Manual mode", "Smart Mode 1", "Smart Mode 2",
	"Toggle BIOS / Smart", "Toggle BIOS / Manual", "Toggle Smart / Manual", "Toggle Smart Mode 1 / 2"
};

void InitHotkeysPage(SettingsContext* ctx, HWND h) {
	for (int i = 0; i < NUM_HOTKEYS; ++i) {
		int comboId = IDC_SET_HK_COMBO_BASE + i;
		int keyId = IDC_SET_HK_KEY_BASE + i;
		FillCombo(h, comboId, kModifierItems, 10, ctx->state.hotkeys[i].method);
		char keyText[8];
		FormatHotkeyToken(ctx->state.hotkeys[i].key, keyText, sizeof(keyText));
		::SetDlgItemTextA(h, keyId, keyText);
		::SendDlgItemMessageA(h, keyId, EM_SETLIMITTEXT, 2, 0);
	}
}

bool ApplyHotkeysPage(SettingsContext* ctx, HWND h) {
	for (int i = 0; i < NUM_HOTKEYS; ++i) {
		int comboId = IDC_SET_HK_COMBO_BASE + i;
		int keyId = IDC_SET_HK_KEY_BASE + i;
		int method = (int)::SendDlgItemMessageA(h, comboId, CB_GETCURSEL, 0, 0);
		if (method == CB_ERR || method < 0 || method > 9) method = 0;

		char keyText[32];
		GetTrimmedText(h, keyId, keyText, sizeof(keyText));
		int key = 0;
		if (method > 0 && keyText[0] != '\0') {
			size_t len = strlen(keyText);
			if (len == 1 && isalnum((unsigned char)keyText[0])) {
				key = toupper((unsigned char)keyText[0]);
			}
			else if (len == 2 && (keyText[0] == 'F' || keyText[0] == 'f') &&
					keyText[1] >= '1' && keyText[1] <= '9') {
				key = VK_F1 + (keyText[1] - '1');
			}
			else {
				char msg[256];
				sprintf_s(msg, sizeof(msg),
					"Invalid key for \"%s\". Use one letter/digit or F1-F9, or clear the key to disable.",
					kHotkeyLabels[i]);
				ShowSettingsError(h, msg);
				return false;
			}
		}
		ctx->state.hotkeys[i].method = (method > 0 && key != 0) ? method : 0;
		ctx->state.hotkeys[i].key = (method > 0 && key != 0) ? key : 0;
	}
	return true;
}

INT_PTR CALLBACK HotkeysPageProc(HWND hwndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) {
	if (uMsg == WM_INITDIALOG) {
		SettingsContext* ctx = (SettingsContext*)((PROPSHEETPAGE*)lParam)->lParam;
		::SetWindowLongPtr(hwndDlg, DWLP_USER, (LONG_PTR)ctx);
		ctx->pageHotkeys = hwndDlg;
		InitHotkeysPage(ctx, hwndDlg);
		return TRUE;
	}
	if (uMsg == WM_NOTIFY) {
		NMHDR* nm = (NMHDR*)lParam;
		if (nm->code == PSN_APPLY) {
			SettingsContext* ctx = PageContext(hwndDlg);
			bool ok = ApplyHotkeysPage(ctx, hwndDlg);
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, ok ? PSNRET_NOERROR : PSNRET_INVALID_NOCHANGEPAGE);
			return TRUE;
		}
		if (nm->code == PSN_SETACTIVE) {
			::SetWindowLongPtr(hwndDlg, DWLP_MSGRESULT, 0);
			return TRUE;
		}
	}
	(void)wParam;
	return FALSE;
}

} // namespace

// ------------------------------------------------------------------
// FANCONTROL methods
// ------------------------------------------------------------------
void FANCONTROL::RegisterConfiguredHotkeys() {
	if (!this->hwndDialog) return;
	for (int id = 1; id <= 9; ++id) {
		::UnregisterHotKey(this->hwndDialog, id);
	}
	if (this->HK_BIOS_Method && this->HK_BIOS) ::RegisterHotKey(this->hwndDialog, 1, this->HK_BIOS_Method, this->HK_BIOS);
	if (this->HK_Smart_Method && this->HK_Smart) ::RegisterHotKey(this->hwndDialog, 2, this->HK_Smart_Method, this->HK_Smart);
	if (this->HK_Manual_Method && this->HK_Manual) ::RegisterHotKey(this->hwndDialog, 3, this->HK_Manual_Method, this->HK_Manual);
	if (this->HK_SM1_Method && this->HK_SM1) ::RegisterHotKey(this->hwndDialog, 4, this->HK_SM1_Method, this->HK_SM1);
	if (this->HK_SM2_Method && this->HK_SM2) ::RegisterHotKey(this->hwndDialog, 5, this->HK_SM2_Method, this->HK_SM2);
	if (this->HK_TG_BS_Method && this->HK_TG_BS) ::RegisterHotKey(this->hwndDialog, 6, this->HK_TG_BS_Method, this->HK_TG_BS);
	if (this->HK_TG_BM_Method && this->HK_TG_BM) ::RegisterHotKey(this->hwndDialog, 7, this->HK_TG_BM_Method, this->HK_TG_BM);
	if (this->HK_TG_MS_Method && this->HK_TG_MS) ::RegisterHotKey(this->hwndDialog, 8, this->HK_TG_MS_Method, this->HK_TG_MS);
	if (this->HK_TG_12_Method && this->HK_TG_12) ::RegisterHotKey(this->hwndDialog, 9, this->HK_TG_12_Method, this->HK_TG_12);
}

void FANCONTROL::ApplySmartProfile(int profile) {
	this->LastSmartLevel = -1;
	if (profile == 1 && this->SmartLevels2[0].temp2 != 0) {
		for (int i = 0; i < 32; ++i) {
			this->SmartLevels[i].temp = this->SmartLevels2[i].temp2;
			this->SmartLevels[i].fan = this->SmartLevels2[i].fan2;
			this->SmartLevels[i].hystUp = this->SmartLevels2[i].hystUp2;
			this->SmartLevels[i].hystDown = this->SmartLevels2[i].hystDown2;
		}
		this->IndSmartLevel = 1;
	}
	else {
		for (int i = 0; i < 32; ++i) {
			this->SmartLevels[i].temp = this->SmartLevels1[i].temp1;
			this->SmartLevels[i].fan = this->SmartLevels1[i].fan1;
			this->SmartLevels[i].hystUp = this->SmartLevels1[i].hystUp1;
			this->SmartLevels[i].hystDown = this->SmartLevels1[i].hystDown1;
		}
		this->IndSmartLevel = 0;
	}
}

void FANCONTROL::ApplySettingsAfterReload(int oldShowTempIcon, int oldActiveMode,
		int oldStartMinimized, int oldSlimDialog) {
	HWND h = this->hwndDialog;
	if (!h) return;

	BOOL active = (this->ActiveMode != 0);
	::EnableWindow(::GetDlgItem(h, 8300), active);
	::EnableWindow(::GetDlgItem(h, 8301), active);
	::EnableWindow(::GetDlgItem(h, 8302), active);
	::EnableWindow(::GetDlgItem(h, 8310), active);

	int currentMode = this->CurrentModeFromDialog();
	if (!active) {
		this->ModeToDialog(0);
		this->CurrentMode = 0;
		this->PreviousMode = 1;
	}
	else if (oldActiveMode == 0 || currentMode < 1 || currentMode > 3) {
		this->ModeToDialog(this->ActiveMode);
		this->CurrentMode = this->ActiveMode;
		this->PreviousMode = 1;
	}

	if (this->CurrentMode != 3) {
		char manBuf[16];
		sprintf_s(manBuf, sizeof(manBuf), "%d", this->ManFanSpeed);
		::SetDlgItemTextA(h, 8310, manBuf);
	}

	::KillTimer(h, 1);
	this->m_fanTimer = ::SetTimer(h, 1, (UINT)this->Cycle * 1000, NULL);
	::KillTimer(h, 3);
	this->m_iconTimer = ::SetTimer(h, 3, (UINT)this->IconCycle * 1000, NULL);
	::KillTimer(h, 4);
	if (this->ReIcCycle) {
		this->m_renewTimer = ::SetTimer(h, 4, (UINT)this->ReIcCycle * 1000, NULL);
	}
	else {
		this->m_renewTimer = 0;
	}

	this->RegisterConfiguredHotkeys();

	::SetWindowPos(h, this->StayOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
		0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

	if (this->ShowTempIcon != oldShowTempIcon) {
		if (this->ShowTempIcon == 0) {
			this->RemoveTextIcons();
			if (!this->pTaskbarIcon) {
				this->pTaskbarIcon = new TASKBARICON(h, 10, "TPFanControl");
				this->pTaskbarIcon->SetIcon(this->CurrentIcon);
			}
		}
		else {
			if (this->pTaskbarIcon) {
				delete this->pTaskbarIcon;
				this->pTaskbarIcon = NULL;
			}
			this->RemoveTextIcons();
			this->ProcessTextIcons();
		}
	}
	else if (this->ShowTempIcon == 1) {
		this->RemoveTextIcons();
		this->ProcessTextIcons();
	}
	if (this->pTaskbarIcon)
		this->pTaskbarIcon->SetTooltip(this->TrayTooltip());

	::PostMessage(h, WM__GETDATA, 0, 0);

	if ((oldStartMinimized != 0) != (this->StartMinimized != 0) ||
			(oldSlimDialog != 0) != (this->SlimDialog != 0)) {
		::MessageBoxA(h,
			"Settings were saved and applied.\r\n"
			"Start minimized and Slim dialog changes will take effect after the program is restarted.",
			"TPFanControl", MB_OK | MB_ICONINFORMATION);
	}
}

void FANCONTROL::ShowSettingsDialog() {
	SettingsContext ctx;
	memset(&ctx, 0, sizeof(ctx));
	InitSettingsDefaults(&ctx.state);
	if (!LoadSettingsFromIni("TPFanControl.ini", &ctx.state) &&
		::GetFileAttributesA("TPFanControl.ini") != INVALID_FILE_ATTRIBUTES) {
		::MessageBoxA(hwndDialog, "Cannot read TPFanControl.ini.", "TPFanControl", MB_OK | MB_ICONERROR);
		return;
	}
	ctx.smartProfile = ctx.state.profile2Enabled ? IndSmartLevel : 0;
	ctx.selectedLevel = -1;
	ctx.sensorIndex = 0;

	PROPSHEETPAGEA pages[5];
	memset(pages, 0, sizeof(pages));
	pages[0].dwSize = sizeof(PROPSHEETPAGEA);
	pages[0].dwFlags = PSP_DEFAULT;
	pages[0].hInstance = this->m_hinstapp;
	pages[0].pszTemplate = MAKEINTRESOURCEA(IDD_SET_GENERAL);
	pages[0].pfnDlgProc = GeneralPageProc;
	pages[0].lParam = (LPARAM)&ctx;

	pages[1].dwSize = sizeof(PROPSHEETPAGEA);
	pages[1].dwFlags = PSP_DEFAULT;
	pages[1].hInstance = this->m_hinstapp;
	pages[1].pszTemplate = MAKEINTRESOURCEA(IDD_SET_SMART);
	pages[1].pfnDlgProc = SmartPageProc;
	pages[1].lParam = (LPARAM)&ctx;

	pages[2].dwSize = sizeof(PROPSHEETPAGEA);
	pages[2].dwFlags = PSP_DEFAULT;
	pages[2].hInstance = this->m_hinstapp;
	pages[2].pszTemplate = MAKEINTRESOURCEA(IDD_SET_SENSORS);
	pages[2].pfnDlgProc = SensorsPageProc;
	pages[2].lParam = (LPARAM)&ctx;

	pages[3].dwSize = sizeof(PROPSHEETPAGEA);
	pages[3].dwFlags = PSP_DEFAULT;
	pages[3].hInstance = this->m_hinstapp;
	pages[3].pszTemplate = MAKEINTRESOURCEA(IDD_SET_INTERFACE);
	pages[3].pfnDlgProc = InterfacePageProc;
	pages[3].lParam = (LPARAM)&ctx;

	pages[4].dwSize = sizeof(PROPSHEETPAGEA);
	pages[4].dwFlags = PSP_DEFAULT;
	pages[4].hInstance = this->m_hinstapp;
	pages[4].pszTemplate = MAKEINTRESOURCEA(IDD_SET_HOTKEYS);
	pages[4].pfnDlgProc = HotkeysPageProc;
	pages[4].lParam = (LPARAM)&ctx;

	PROPSHEETHEADERA psh;
	memset(&psh, 0, sizeof(psh));
	psh.dwSize = sizeof(PROPSHEETHEADERA);
	psh.dwFlags = PSH_PROPSHEETPAGE | PSH_NOAPPLYNOW;
	psh.hwndParent = this->hwndDialog;
	psh.hInstance = this->m_hinstapp;
	psh.pszCaption = "TPFanControl Settings";
	psh.nPages = 5;
	psh.ppsp = pages;
	psh.nStartPage = 0;

	int result = (int)::PropertySheetA(&psh);
	if (result != IDOK) return;

	int oldShowTempIcon = this->ShowTempIcon;
	int oldActiveMode = this->ActiveMode;
	int oldStartMinimized = this->StartMinimized;
	int oldSlimDialog = this->SlimDialog;
	if (oldActiveMode && !ctx.state.active && !SetFan("Monitoring only", 0x80)) {
		::MessageBoxA(hwndDialog, "Could not return fan control to BIOS. Settings were not saved.",
			"TPFanControl", MB_OK | MB_ICONERROR);
		return;
	}

	std::string error;
	if (!SaveSettingsToIni("TPFanControl.ini", ctx.state, &error)) {
		char msg[512];
		sprintf_s(msg, sizeof(msg), "Could not save TPFanControl.ini:\r\n%s", error.c_str());
		::MessageBoxA(this->hwndDialog, msg, "TPFanControl", MB_OK | MB_ICONERROR);
		return;
	}

	if (ctx.startupRequested != ctx.startupEnabled) {
		HRESULT hr = UpdateStartupTask(ctx.startupRequested ? StartupOperation::Enable : StartupOperation::Disable);
		if (FAILED(hr)) {
			char msg[256];
			sprintf_s(msg, sizeof(msg),
				"Could not %s Windows startup (error 0x%08lX).\r\n"
				"Run TPFanControl as administrator and check that Task Scheduler is running.",
				ctx.startupRequested ? "enable" : "disable", static_cast<unsigned long>(hr));
			ShowSettingsError(hwndDialog, msg);
		}
	}

	if (!this->ReadConfig("TPFanControl.ini", true)) {
		::MessageBoxA(hwndDialog, "Settings saved, but TPFanControl.ini could not be reloaded.",
			"TPFanControl", MB_OK | MB_ICONERROR);
		return;
	}
	this->ApplySettingsAfterReload(oldShowTempIcon, oldActiveMode, oldStartMinimized, oldSlimDialog);
}
