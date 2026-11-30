// 设置页：参考 macOS「系统设置」——左侧分区栏，右侧分组列表（可上下滑动）
// 分区：连接（电脑 + Wi-Fi）/ 声音 / 显示 / 雷达 / 关于。设置存 NVS；声音相关的经串口 "CFG {...}" 同步给 bridge
// 点击用「命中表」：每帧画控件时登记位置，点按时倒序查找（后画的在上层）

const int SET_SB = 96;               // 左侧分区栏宽度（分区名都是两个字，窄一点给右边留地方）
const int SET_PX = 108, SET_PW = 364;  // 右侧内容区 x 与宽度
const int SET_TOP = 42;              // 内容区起点（上面是标题栏）
const int SET_ROW = 34;              // 普通行高

// 命中 id
enum {
  H_NONE, H_HOME, H_SEC0,  // H_SEC0..+3：分区
  H_VOL = 10, H_MUTE, H_SFX, H_VOICE, H_DSEC0, H_MREACT = 20, H_MMUTE, H_GREET, H_RSEAT, H_PRIV, H_ROPEN,
  H_SLEEP0 = 26,  // 26~29：熄屏时长
  H_BRIGHT = 30, H_NIGHT = 32, H_ACCT = 33, H_DIAG = 34, H_POWEROFF = 35, H_CLOCK = 36, H_MICPAUSE, H_SEATCAL, H_SEATCLR,  // id 都要小于 H_WSCAN
  H_OFFNO = 200, H_OFFYES,  // 关机确认框（命中表最后登记，盖住下面所有控件）
  H_WSCAN = 40, H_WFORGET, H_AG0 = 42,  // H_AG0..H_AG0+2：Agent 开关（42~44，空出 41 给 Wi-Fi 的「忘记」）
  H_WNET = 50,  // H_WNET + i：第 i 个网络
  H_PCADD = 100, H_PCALLOW, H_PCDENY, H_PCPREF, H_PCDEL, H_PC0 = 110,  // 电脑：H_PC0 + i 是第 i 台
};

struct SetHit { int16_t x, y, w, h; uint8_t id; };
SetHit setHits[48];
int setHitN = 0;
int setSlider = 0;  // 正在拖的滑块 id
uint32_t cfgSentAt = 0;
bool cfgDirty = true;

const int DSEC_OPT[4] = {20, 60, 180, 0};
const char *DSEC_LABEL[4] = {"20 秒", "1 分", "3 分", "不播"};

// 内容区的控件滚到标题栏下面就不登记，免得点标题栏误触
void setHit(int x, int y, int w, int h, int id) {
  bool chrome = id < H_VOL;
  if (setHitN >= 48 || (!chrome && (y + h <= SET_TOP || y >= 272))) return;
  if (!chrome && y < SET_TOP) { h -= SET_TOP - y; y = SET_TOP; }
  setHits[setHitN++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint8_t)id};
}

int setHitAt(int x, int y) {
  for (int i = setHitN - 1; i >= 0; i--) {
    const SetHit &h = setHits[i];
    if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return h.id;
  }
  return H_NONE;
}

// ---------- 读写 ----------
void settingsLoad() {
  doneDay = prefs.getInt("dnday", -1);  // 今天完成的任务数：存在 NVS 里，重启 / 烧录后不清零
  doneToday[0] = prefs.getInt("dn0", 0);
  doneToday[1] = prefs.getInt("dn1", 0);
  doneToday[2] = prefs.getInt("dn2", 0);
  cfgSfx = prefs.getBool("sfx", true);
  cfgVoice = prefs.getBool("voice", false);
  spkMute = prefs.getBool("mute", false);
  cfgDoneSec = prefs.getUShort("dsec", 20);
  cfgMicReact = prefs.getBool("mreact", true);
  cfgBright = constrain(prefs.getUChar("bright", 100), 10, 100);
  cfgMeetMute = prefs.getBool("mmute", true);
  cfgGreet = prefs.getBool("greet", true);
  cfgClock = prefs.getBool("clock", true);
  cfgShowAcct = prefs.getBool("acct", false);
  cfgRadarSeat = prefs.getBool("rseat", true);
  cfgPrivacy = prefs.getBool("priv", true);
  cfgSleepMin = prefs.getUChar("sleepm", 15);
  cfgMicPause = prefs.getBool("micpause", true);
  cfgNightDim = prefs.getBool("night", true);
  seatCal = prefs.getBool("seatcal", false);
  seatCalX = prefs.getShort("seatx", 0);
  seatCalY = prefs.getShort("seaty", 800);
  int m = prefs.getUChar("agents", 0x07) & 0x07;
  for (int i = 0; i < AG_N; i++) cfgAgOn[i] = (m & (1 << i)) != 0;
  agNormalize();
}

void settingsSave() {
  prefs.putBool("sfx", cfgSfx);
  prefs.putBool("voice", cfgVoice);
  prefs.putBool("mute", spkMute);
  prefs.putUShort("dsec", cfgDoneSec);
  prefs.putBool("mreact", cfgMicReact);
  prefs.putUChar("bright", cfgBright);
  prefs.putBool("mmute", cfgMeetMute);
  prefs.putBool("greet", cfgGreet);
  prefs.putBool("clock", cfgClock);
  prefs.putBool("acct", cfgShowAcct);
  prefs.putBool("rseat", cfgRadarSeat);
  prefs.putBool("priv", cfgPrivacy);
  prefs.putUChar("sleepm", cfgSleepMin);
  prefs.putBool("micpause", cfgMicPause);
  prefs.putBool("night", cfgNightDim);
  prefs.putUChar("agents", agMask());
  cfgDirty = true;
}

// bridge 的 /audio 改声音开关：{"t":"ui","voice":0,"sfx":1,"mute":0,"dsec":60}；/agents 改 Agent：{"t":"ui","agents":6}
void settingsFromJson(JsonDocument &doc) {
  bool any = false;
  if (doc["voice"].is<int>()) { cfgVoice = (int)doc["voice"] == 1; any = true; }
  if (doc["sfx"].is<int>()) { cfgSfx = (int)doc["sfx"] == 1; any = true; }
  if (doc["mute"].is<int>()) { spkMute = (int)doc["mute"] == 1; any = true; }
  if (doc["dsec"].is<int>()) { cfgDoneSec = constrain((int)doc["dsec"], 0, 65535); any = true; }
  if (doc["agents"].is<int>()) {
    int m = (int)doc["agents"] & 0x07;
    if (m) {  // 至少留一个；0 当成误输入，不把三个全关掉
      for (int i = 0; i < AG_N; i++) cfgAgOn[i] = (m & (1 << i)) != 0;
      any = true;
    }
  }
  if (any) {
    agNormalize();
    settingsSave();
  }
}

// 变了马上报，平时每 10 秒报一次（bridge 重启后也能拿到）
void settingsTick(uint32_t now) {
  static bool lastTalk = false;
  if (userTalking() != lastTalk) {  // 有人说话 / 停了：马上告诉 bridge，免得它排队说话
    lastTalk = !lastTalk;
    cfgDirty = true;
  }
  if (!cfgDirty && now - cfgSentAt < 10000) return;
  cfgDirty = false;
  cfgSentAt = now;
  Host.printf("CFG {\"voice\":%d,\"sfx\":%d,\"mute\":%d,\"dsec\":%d,\"vol\":%d,\"greet\":%d,\"mmute\":%d,\"talk\":%d,\"agents\":%d}\n",
                cfgVoice, cfgSfx, spkMute, cfgDoneSec, spkVol, cfgGreet, cfgMeetMute, userTalking(), agMask());
}

void settingsOpen() {
  if (setSec == 1) wifiStartScan();
}

// ---------- 控件 ----------
// 开关：40×22，开 = 绿底、滑块在右。滑块和底槽一样切角；开时是带一点绿的浅色、下面压一道暗绿阴影，关时是灰色
void pxToggle(int x, int y, bool on) {
  uint16_t c = on ? P_GREEN : P_EDGE;
  pxPanel(x, y, 40, 22, c, c, false);
  int kx = on ? x + 21 : x + 3;
  if (on) pxPanel(kx, y + 4, 16, 16, mix565(P_GREEN, P_BG, 110), mix565(P_GREEN, P_BG, 110), false);
  uint16_t knob = on ? mix565(P_TEXT, P_GREEN, 50) : mix565(P_TEXT, P_DIM, 110);  // 关着的把手也要够亮，开关一眼分得清
  pxPanel(kx, y + 3, 16, 15, knob, knob, false);
}

// 滑块：方块轨道 + 白色方块把手；frac 0~1
void pxSlider(int x, int y, int w, float frac, bool dim) {
  int kx = x + (int)((w - 10) * constrain(frac, 0.0f, 1.0f));
  gfx->fillRect(x, y + 6, w, 6, P_EDGE);
  gfx->fillRect(x, y + 6, kx - x + 5, 6, dim ? P_DIM : P_ACCENT);
  pxPanel(kx, y, 10, 18, P_TEXT, P_TEXT, false);
}

// 分段选择：等宽格子，选中格紫底
void pxSegment(int x, int y, int cw, int n, const char *const *labels, int sel, int idBase) {
  pxSegDraw(x, y, cw, n, labels, sel, 24);  // 统一样式（ui_pixel.ino）
  for (int i = 0; i < n; i++) setHit(x + i * cw, y - 5, cw, 34, idBase + i);
}

// 分组标题 / 脚注 / 分组底板 / 行
int setGroupHead(const String &s, int y) {
  pxText(s, SET_PX + 4, y + 13, P_DIM, 1);
  return y + 20;
}

int setFootnote(const String &s, int y) {
  pxText(s, SET_PX + 4, y + 16, P_DIM, 1);
  return y + 24;
}

void setGroup(int y, int rows, int extraH = 0);
void setGroup(int y, int rows, int extraH) {
  pxPanel(SET_PX, y, SET_PW, rows * SET_ROW + extraH + 4, P_PANEL, P_EDGE, true);
}

// 一行：左边标题，右边开关；返回下一行 y
int setToggleRow(const String &label, bool on, int y, int id, bool first) {
  if (!first) pxDots(SET_PX + 10, SET_PX + SET_PW - 10, y, P_GRID);
  pxText(label, SET_PX + 14, y + 22, P_TEXT, 1);
  pxToggle(SET_PX + SET_PW - 54, y + 6, on);
  setHit(SET_PX, y, SET_PW, SET_ROW, id);
  return y + SET_ROW;
}

// 滑块行：标题 + 滑块 + 数值；滑块命中区占整行
const int SLIDE_X = SET_PX + 64, SLIDE_W = SET_PW - 64 - 52;
int setSliderRow(const String &label, int val, bool dim, int y, int id, bool first) {
  if (!first) pxDots(SET_PX + 10, SET_PX + SET_PW - 10, y, P_GRID);
  pxText(label, SET_PX + 14, y + 25, P_TEXT, 1);
  pxSlider(SLIDE_X, y + 11, SLIDE_W, val / 100.0f, dim);
  String v = dim ? String("静音") : String(val) + "%";
  pxText(v, SET_PX + SET_PW - 14 - pxW(v, 1), y + 25, dim ? P_DIM : P_TEXT, 1);
  setHit(SET_PX, y, SET_PW, 40, id);
  return y + 40;
}

// ---------- 各分区 ----------
int drawSoundPane(int y) {
  int y0 = y;
  y = setGroupHead("输出", y);
  setGroup(y, 2, 40);
  int ry = y + 2;
  ry = setSliderRow("音量", spkVol, spkMute, ry, H_VOL, true);
  ry = setToggleRow("静音", spkMute, ry, H_MUTE, false);
  ry = setToggleRow("有人说话时不播报", cfgMeetMute, ry, H_MMUTE, false);
  y = ry + 10;

  y = setGroupHead("任务提醒", y);  // 三个 Agent 共用，各有一套音色
  setGroup(y, cfgVoice ? 4 : 3);
  ry = y + 2;
  ry = setToggleRow("提示音", cfgSfx, ry, H_SFX, true);
  ry = setToggleRow("语音播报", cfgVoice, ry, H_VOICE, false);
  if (cfgVoice) {  // 只有开着语音播报才有意义：关着时整行不出现
    pxDots(SET_PX + 10, SET_PX + SET_PW - 10, ry, P_GRID);
    pxText("耗时超过才播报", SET_PX + 14, ry + 22, P_TEXT, 1);
    int sel = -1;  // bridge 可以设任意秒数：不在这几档里就都不高亮
    for (int i = 0; i < 4; i++)
      if (DSEC_OPT[i] == cfgDoneSec) sel = i;
    pxSegment(SET_PX + SET_PW - 12 - 4 * 50, ry + 5, 50, 4, DSEC_LABEL, sel, H_DSEC0);
    ry += SET_ROW;
  }
  ry = setToggleRow("离开回来时打招呼", cfgGreet, ry, H_GREET, false);
  y = ry + 10;

  y = setGroupHead("麦克风", y + 4);
  setGroup(y, 2);
  ry = y + 2;
  ry = setToggleRow("角色对声音做反应", cfgMicReact, ry, H_MREACT, true);
  ry = setToggleRow("离开时暂停麦克风", cfgMicPause, ry, H_MICPAUSE, false);
  y = ry + 10;
  return y + 8 - y0;
}

// 诊断：麦克风实时听到什么 + 6 个频点（关于 → 诊断里展开）
int drawMicDiag(int ry) {
  pxDots(SET_PX + 10, SET_PX + SET_PW - 10, ry, P_GRID);
  String cls = soundClass();
  uint16_t cc = cls == "说话" ? C_YELLOW : (cls == "音乐" ? P_ACCENT : (cls == "敲击" ? C_CLAUDE : (cls == "安静" ? P_DIM : P_GREEN)));
  pxText("听到", SET_PX + 14, ry + 22, P_TEXT, 1);
  pxText(cls, SET_PX + 56, ry + 22, cc, 1);
  float f = micOn ? constrain((micDb + 70) / 70, 0.0f, 1.0f) : 0;
  pxSegBar(SET_PX + 140, ry + 12, SET_PW - 154, 10, f, micOn ? P_GREEN : P_EDGE, P_EDGE);
  ry += SET_ROW;
  // 频谱：6 个频点，中间四个（人声区）用绿色
  pxDots(SET_PX + 10, SET_PX + SET_PW - 10, ry, P_GRID);
  static const char *const FL[6] = {"250", "500", "1k", "2k", "3k", "5k"};
  int bw = (SET_PW - 28) / 6;
  for (int k = 0; k < 6; k++) {
    int bx = SET_PX + 14 + k * bw, bh = micOn ? (int)constrain((micBand[k] + 90) / 70 * 16, 0.0f, 16.0f) : 0;
    gfx->fillRect(bx, ry + 6, bw - 22, 16, P_EDGE);
    gfx->fillRect(bx, ry + 22 - bh, bw - 22, bh, (k >= 1 && k <= 4) ? P_GREEN : P_DIM);
    pxText(FL[k], bx + bw - 20, ry + 22, P_DIM, 1);
  }
  return ry + SET_ROW;
}

int drawDisplayPane(int y) {
  int y0 = y;
  y = setGroupHead("屏幕", y);
  setGroup(y, 1, 40);
  int ry = y + 2;
  ry = setSliderRow("亮度", cfgBright, false, ry, H_BRIGHT, true);
  ry = setToggleRow("夜里自动调暗", cfgNightDim, ry, H_NIGHT, false);
  y = ry + 10;

  y = setGroupHead("节能", y);
  setGroup(y, 1);
  ry = y + 2;
  pxText(cfgClock ? "离开后调暗" : "离开后熄屏", SET_PX + 14, ry + 22, P_TEXT, 1);  // 开着时钟：白天调暗、夜里才熄屏
  static const char *const SLEEP_L[4] = {"5 分", "15 分", "30 分", "从不"};
  static const int SLEEP_V[4] = {5, 15, 30, 0};
  int ssel = 3;
  for (int i = 0; i < 4; i++)
    if (SLEEP_V[i] == cfgSleepMin) ssel = i;
  pxSegment(SET_PX + SET_PW - 12 - 4 * 50, ry + 5, 50, 4, SLEEP_L, ssel, H_SLEEP0);
  ry += SET_ROW;
  y = ry + 10;

  y = setGroupHead("界面", y);
  setGroup(y, 2);
  ry = y + 2;
  ry = setToggleRow("离开时显示时钟", cfgClock, ry, H_CLOCK, true);
  ry = setToggleRow("显示完整账号（邮箱）", cfgShowAcct, ry, H_ACCT, false);
  y = ry + 10;
  return y + 8 - y0;
}

// 伙伴：哪个 Agent 出现在首页、Buddy 页和通知里。至少保留一个，免得整块屏没有可显示的伙伴
int drawAgentPane(int y) {
  int y0 = y;
  y = setGroupHead("启用", y);
  setGroup(y, 3);
  int ry = y + 2;
  ry = setToggleRow("Claude Code", cfgAgOn[0], ry, H_AG0, true);
  ry = setToggleRow("Codex", cfgAgOn[1], ry, H_AG0 + 1, false);
  ry = setToggleRow("DeepSeek", cfgAgOn[2], ry, H_AG0 + 2, false);
  y = ry + 10;
  y = setFootnote("关闭后隐藏角色、页面、卡片和通知；至少保留一个", y - 4);
  return y + 8 - y0;
}

int setInfoRow(const String &k, const String &v, int y, bool first) {
  if (!first) pxDots(SET_PX + 10, SET_PX + SET_PW - 10, y, P_GRID);
  pxText(k, SET_PX + 14, y + 21, P_DIM, 1);
  pxText(v, SET_PX + SET_PW - 14 - pxW(v, 1), y + 21, P_TEXT, 1);
  return y + 30;
}

bool setDiagOpen = false;  // 关于 → 诊断：默认收起

// 雷达每秒收到几帧（诊断用）
int radarFps() {
  static uint32_t fAt = 0, fN = 0;
  static int fps = 0;
  if (millis() - fAt > 1000) { fps = radarFrames - fN; fN = radarFrames; fAt = millis(); }
  return fps;
}

int drawAboutPane(int y) {
  int y0 = y;
  int ry;
  // 日常要看的放最上面：作者、连没连上电脑、固件版本
  pxPanel(SET_PX, y, SET_PW, 4 * 30 + 4, P_PANEL, P_EDGE, true);
  ry = y + 2;
  ry = setInfoRow("作者", "@bruc3van", ry, true);
  pxXLogo(SET_PX + SET_PW - 14 - pxW("@bruc3van", 1) - 18, ry - 30 + 10, P_TEXT);  // X 图标贴在账号左边
  bool br = mode != M_OFFLINE && lastMsgAt;
  ry = setInfoRow("桥接", br ? netLinkText() : String("未连接 · ") + netLinkText(), ry, false);
  ry = setInfoRow("固件", String(FW_VERSION), ry, false);
  ry = setInfoRow("设备", "JC4827W543 · 4.3 寸", ry, false);
  y = ry + 10;
  if (batHas || batUsb) {
    y = setGroupHead("电源", y);
    // 上次续航：从拔掉 USB 到低电量关机（hw_bat.ino）
    String life = batLifeSec ? fmtDuration(batLifeSec) + (batLifePct >= 0 ? "（从 " + String(batLifePct) + "% 起）" : String("")) : String("");
    int lifeRow = batLifeSec ? 1 : 0;
    if (batHas) {
      pxPanel(SET_PX, y, SET_PW, (4 + lifeRow) * 30 + 4, P_PANEL, P_EDGE, true);
      ry = y + 2;
      ry = setInfoRow("电量", String(batPct) + "%（大概）", ry, true);
      ry = setInfoRow("电压", String(batV, 2) + " V", ry, false);
      ry = setInfoRow("状态", batState(), ry, false);
      uint32_t run = batRunSec(millis());
      ry = setInfoRow("本次已用", run ? fmtDuration(run) : String("—"), ry, false);
      if (lifeRow) ry = setInfoRow("上次续航", life, ry, false);
      y = ry + 10;
    } else {  // 插着 USB：读不出有没有电池，见 hw_bat.ino
      pxPanel(SET_PX, y, SET_PW, (1 + lifeRow) * 30 + 4, P_PANEL, P_EDGE, true);
      ry = setInfoRow("状态", batState(), y + 2, true);
      if (lifeRow) ry = setInfoRow("上次续航", life, ry, false);
      y = ry + 10;
    }
  }
  // 诊断：调试才看的信息，默认收起
  y = setGroupHead("诊断", y);
  pxPanel(SET_PX, y, SET_PW, SET_ROW + 4 + (setDiagOpen ? 6 * 30 + 2 * SET_ROW : 0), P_PANEL, P_EDGE, true);
  ry = y + 2;
  pxText("诊断信息", SET_PX + 14, ry + 22, P_TEXT, 1);
  String fold = setDiagOpen ? "收起" : "展开";
  pxText(fold, SET_PX + SET_PW - 14 - pxW(fold, 1), ry + 22, P_ACCENT, 1);
  setHit(SET_PX, ry, SET_PW, SET_ROW, H_DIAG);
  ry += SET_ROW;
  if (setDiagOpen) {
    pxDots(SET_PX + 10, SET_PX + SET_PW - 10, ry, P_GRID);
    ry = setInfoRow("芯片", "ESP32-S3 · " + String(ESP.getCpuFreqMHz()) + " MHz", ry, true);
    ry = setInfoRow("可用内存", String(ESP.getFreeHeap() / 1024) + " KB · PSRAM " + String(ESP.getFreePsram() / 1024) + " KB", ry, false);
    ry = setInfoRow("已运行", fmtDuration(millis() / 1000), ry, false);
    ry = setInfoRow("雷达", radarFresh() ? String(radarFps()) + " 帧/秒" : String("未连接（P1）"), ry, false);
    // LD2450 本身的能力（手册）：最远 6 米、左右各 60°、同时最多 3 人；你正后方被你身体挡住，看不到
    ry = setInfoRow("雷达范围", "6 米 · 左右各 60° · 最多 3 人", ry, false);
    ry = setInfoRow("雷达盲区", "你正后方（被你挡住）", ry, false);
    ry = drawMicDiag(ry);
  }
  y = ry + 10;
  return y + 8 - y0;
}

// ---------- 电脑（Wi-Fi 配对的电脑，net_link.ino）----------
int pcSel = -1;  // 点开了哪一台

void pxButton(const String &label, int x, int y, int w, bool primary, int id) {
  pxPanel(x, y, w, 30, primary ? P_ACCENT : P_PANEL, primary ? P_ACCENT : P_EDGE, true);
  pxText(label, x + (w - pxW(label, 1)) / 2, y + 20, primary ? P_BG : P_TEXT, 1);
  setHit(x, y - 4, w, 38, id);
}

int drawPcPane(int y, uint32_t now) {
  int y0 = y, ry;
  int sas = pairSas;
  if (sas >= 0) {  // 有电脑请求配对：核对验证码
    y = setGroupHead("配对请求", y);
    pxPanel(SET_PX, y, SET_PW, 150, P_PANEL, P_EDGE, true);
    pxText(String(pairReqName) + " 请求配对", SET_PX + 14, y + 24, P_TEXT, 1);
    pxText("电脑上显示的验证码一致才点「允许」", SET_PX + 14, y + 44, P_DIM, 1);
    char code[8];
    snprintf(code, sizeof(code), "%03d %03d", sas / 1000, sas % 1000);
    pxText(code, SET_PX + (SET_PW - pxW(code, 3)) / 2, y + 92, P_TEXT, 3);
    pxButton("拒绝", SET_PX + 14, y + 108, 140, false, H_PCDENY);
    pxButton("允许", SET_PX + SET_PW - 154, y + 108, 140, true, H_PCALLOW);
    y += 160;
  }
  int n = hostN;
  if (pcSel >= n) pcSel = -1;
  y = setGroupHead("电脑", y);
  pxPanel(SET_PX, y, SET_PW, max(n, 1) * SET_ROW + 4, P_PANEL, P_EDGE, true);
  ry = y + 2;
  if (!n) {
    pxText("还没有", SET_PX + 14, ry + 22, P_DIM, 1);
    ry += SET_ROW;
  }
  for (int i = 0; i < n; i++) {
    if (i) pxDots(SET_PX + 10, SET_PX + SET_PW - 10, ry, P_GRID);
    char name[40];
    bool pref;
    pairLock();
    strlcpy(name, i < hostN ? hosts[i].name : "", sizeof(name));
    pref = i < hostN && !strcmp(prefHid, hosts[i].hid);
    pairUnlock();
    int st = netHostState(i);
    String right = st == 2 ? "正在用" : st == 1 ? (hostNetActive() ? "在线，没在用" : "在线，USB 在用") : "离线";
    if (pref) right = "首选 · " + right;
    pxText(name, SET_PX + 14, ry + 22, i == pcSel ? P_ACCENT : P_TEXT, 1);
    pxText(right + " >", SET_PX + SET_PW - 14 - pxW(right + " >", 1), ry + 22, st == 2 ? P_GREEN : P_DIM, 1);
    setHit(SET_PX, ry, SET_PW, SET_ROW, H_PC0 + i);
    ry += SET_ROW;
  }
  y = ry + 10;
  if (pcSel >= 0) {
    char name[40] = "";
    bool pref = false;
    pairLock();
    if (pcSel < hostN) {
      strlcpy(name, hosts[pcSel].name, sizeof(name));
      pref = !strcmp(prefHid, hosts[pcSel].hid);
    }
    pairUnlock();
    y = setGroupHead(name, y);
    setGroup(y, 2);
    ry = setToggleRow("首选电脑（同时在线时由它控制）", pref, y + 2, H_PCPREF, true);
    pxDots(SET_PX + 10, SET_PX + SET_PW - 10, ry, P_GRID);
    pxText("移除这台电脑", SET_PX + 14, ry + 22, P_RED, 1);
    setHit(SET_PX, ry, SET_PW, SET_ROW, H_PCDEL);
    y = ry + SET_ROW + 10;
  }
  y = setGroupHead("添加", y);
  setGroup(y, 1);
  ry = y + 2;
  if (pairOpen()) {
    int left = (int32_t)(pairOpenUntil - now) / 1000;
    pxText("等电脑连接 · " + String(left / 60) + ":" + (left % 60 < 10 ? "0" : "") + String(left % 60), SET_PX + 14, ry + 22, P_TEXT, 1);
    pxText("取消", SET_PX + SET_PW - 14 - pxW("取消", 1), ry + 22, P_ACCENT, 1);
    setHit(SET_PX, ry, SET_PW, SET_ROW, H_PCADD);
    y = setFootnote("在电脑上运行 buddy pair --wifi", ry + SET_ROW);
  } else {
    pxText("添加电脑（屏幕验证码）", SET_PX + 14, ry + 22, P_TEXT, 1);
    pxText(">", SET_PX + SET_PW - 22, ry + 22, P_DIM, 1);
    setHit(SET_PX, ry, SET_PW, SET_ROW, H_PCADD);
    y = setFootnote("插着 USB 启动桥接时会自动配对", ry + SET_ROW);
  }
  if (pairMsg[0] && now - pairMsgAt < 8000) y = setFootnote(pairMsg, y - 8);
  return y + 8 - y0;
}

// ---------- 分区栏 ----------
// 8×8 图标（放大 2 倍画在彩色方块上）
// ---------- 雷达 ----------
int drawRadarPane(int y) {
  int y0 = y;
  y = setGroupHead("检测", y);
  setGroup(y, 2);
  int ry = y + 2;
  ry = setToggleRow("用雷达判断在不在座位", cfgRadarSeat, ry, H_RSEAT, true);
  ry = setToggleRow("有人靠近时提醒", cfgPrivacy, ry, H_PRIV, false);
  y = ry + 10;

  // 座位：标定你正常坐着的位置（屏幕摆在旁边、雷达转过去时，座位就不在雷达正前方了）
  y = setGroupHead("座位", y);
  setGroup(y, 1);
  ry = y + 2;
  String st;
  uint16_t sc = P_TEXT;
  if (calibUntil) {
    st = calibMsg + " " + String((calibUntil - millis()) / 1000 + 1) + " 秒";
    sc = C_YELLOW;
  } else if (seatCal) {
    int a = (int)(atan2f(seatCalX, max(1, seatCalY)) * 180 / PI);
    st = String(sqrtf((float)seatCalX * seatCalX + (float)seatCalY * seatCalY) / 1000.0f, 2) + " 米 · " +
         (abs(a) < 5 ? String("正前方") : String(a > 0 ? "偏右 " : "偏左 ") + abs(a) + "°");
    sc = P_GREEN;
  } else {
    st = calibMsg.length() ? calibMsg : String("未标定");
    sc = P_DIM;
  }
  pxMarquee(st, SET_PX + 14, ry + 22, sc, 1, 150);
  int bx = SET_PX + SET_PW - 12 - 76;
  pxPanel(bx, ry + 5, 76, 24, calibUntil ? P_EDGE : P_ACCENT, calibUntil ? P_EDGE : P_ACCENT, false);
  pxText("标定", bx + 38 - pxW("标定", 1) / 2, ry + 22, P_BG, 1);
  setHit(bx - 4, ry, 84, SET_ROW, H_SEATCAL);
  if (seatCal && !calibUntil) {
    int cx = bx - 8 - 52;
    pxPanel(cx, ry + 5, 52, 24, P_PANEL, P_EDGE, false);
    pxText("清除", cx + 26 - pxW("清除", 1) / 2, ry + 22, P_DIM, 1);
    setHit(cx - 4, ry, 58, SET_ROW, H_SEATCLR);
  }
  ry += SET_ROW;
  y = ry + 10;

  y = setGroupHead("状态", y + 4);
  pxPanel(SET_PX, y, SET_PW, 3 * 30 + 4 + SET_ROW, P_PANEL, P_EDGE, true);
  ry = y + 2;
  ry = setInfoRow("雷达", radarFresh() ? String("已连接") : String("未连接（P1）"), ry, true);  // 帧率、量程在 关于 → 诊断
  ry = setInfoRow("现在", radarFresh() ? String(radarCount()) + " 人" + (radarSeatPresent() ? " · 你在座位上" : " · 座位没人") : String("—"), ry, false);
  ry = setInfoRow("靠近", privacyOn ? (ghostOn ? String("有人 · 在你身后") : String("有人")) : String("没人"), ry, false);
  pxDots(SET_PX + 10, SET_PX + SET_PW - 10, ry, P_GRID);
  pxText("打开雷达页", SET_PX + 14, ry + 22, P_ACCENT, 1);
  pxText(">", SET_PX + SET_PW - 22, ry + 22, P_DIM, 1);
  setHit(SET_PX, ry, SET_PW, SET_ROW, H_ROPEN);
  ry += SET_ROW;
  return ry + 10 - y0;
}

const char *const SEC_GLYPH[7][8] = {
  {"...1..1.", "..11...1", "1111.1.1", "1111.1.1", "1111.1.1", "1111.1.1", "..11...1", "...1..1."},  // 喇叭
  {"..1111..", ".1....1.", "1..11..1", ".1....1.", "..1..1..", "........", "...11...", "...11..."},  // 连接：Wi-Fi
  {"1..1..1.", ".1...1..", "..111...", "1.111.1.", "..111...", ".1...1..", "1..1..1.", "........"},  // 太阳
  {"", "", "", "", "", "", "", ""},                                                                  // 雷达用 16px 图标
  {"...11...", "...11...", "........", "..111...", "...11...", "...11...", "...11...", "..1111.."},  // i
  {"", "", "", "", "", "", "", ""},                                                                  // 5 是旧的「电脑」，打开时改跳「连接」
  {"..1111..", ".1....1.", "1.1..1.1", "1......1", "1.1111.1", ".1....1.", "..1111..", "...11..."},  // 伙伴：小机器人
};
const char *SEC_NAME[7] = {"声音", "连接", "显示", "雷达", "关于", "连接", "伙伴"};
const int SEC_N = 6, SEC_ORDER[6] = {1, 6, 0, 2, 3, 4};  // 分区栏里的顺序：连接不上时其它设置都没用，「连接」排第一

// 分区图标：16×16 单色（同 magpie 页签，不再用 macOS 的彩色底块）；bg 是图标下面的底色
void drawSecIcon(int i, int x, int y, uint16_t c, uint16_t bg) {
  if (i == 3) {
    drawRadarIcon(x, y, 1, c, c, c, bg);
    return;
  }
  for (int r = 0; r < 8; r++)
    for (int k = 0; k < 8; k++)
      if (SEC_GLYPH[i][r][k] == '1') gfx->fillRect(x + k * 2, y + r * 2, 2, 2, c);
}

void drawSidebar() {
  gfx->fillRect(0, 0, SET_SB, 272, P_PANEL);
  gfx->fillRect(SET_SB, 0, 2, 272, P_EDGE);
  pxHomeBtn(6, 6);
  setHit(0, 0, 50, 44, H_HOME);
  pxU("设置", 46, 26, P_TEXT);
  for (int k = 0; k < SEC_N; k++) {
    int i = SEC_ORDER[k], y = 48 + k * 34;
    bool on = i == setSec;
    if (on) pxPanel(6, y, SET_SB - 12, 32, P_ACCENT, P_ACCENT, false);
    drawSecIcon(i, 14, y + 8, on ? P_BG : P_DIM, on ? P_ACCENT : P_PANEL);
    pxText(SEC_NAME[i], 40, y + 21, on ? P_BG : P_TEXT, 1);
    setHit(0, y - 1, SET_SB, 34, H_SEC0 + i);
  }
  // 关机：放在分区栏最下面，和分区隔开一条点线；点了先弹确认框
  for (int x = 10; x < SET_SB - 10; x += 4) gfx->fillRect(x, 224, 2, 2, P_GRID);
  int py = 232;
  if (offAsk) pxPanel(6, py, SET_SB - 12, 32, P_RED, P_RED, false);
  drawPowerGlyph(14, py + 8, offAsk ? P_BG : P_RED);
  pxText("关机", 40, py + 21, offAsk ? P_BG : P_RED, 1);
  setHit(0, py - 4, SET_SB, 40, H_POWEROFF);
}

// 电源图标：8×8 格、每格 2px（同分区图标）
void drawPowerGlyph(int x, int y, uint16_t c) {
  static const char *g[8] = {"...11...", ".1.11.1.", "1..11..1", "1..11..1", "1......1", "1......1", ".1....1.", "..1111.."};
  for (int r = 0; r < 8; r++)
    for (int k = 0; k < 8; k++)
      if (g[r][k] == '1') gfx->fillRect(x + k * 2, y + r * 2, 2, 2, c);
}

// 关机确认框：盖在设置页中间，点框外 = 取消
void drawPowerOffAsk() {
  setHitN = 0;  // 只留确认框的命中区，下面的控件点不到
  setHit(0, 0, 480, 272, H_OFFNO);
  // 背景压暗到约 37%：直接改画布里每个像素（RGB565 三个分量各自右移，两个像素一起算），文字只是变暗，不会被打散
  uint16_t *fb = gfx->getFramebuffer();
  if (fb) {
    uint32_t *q = (uint32_t *)fb;
    for (int i = 0; i < 480 * 272 / 2; i++) {
      uint32_t c = q[i];
      q[i] = ((c >> 2) & 0x39E739E7) + ((c >> 3) & 0x18E318E3);
    }
  }
  const int w = 300, h = 150, x = (480 - w) / 2, y = (272 - h) / 2;
  pxPanel(x, y, w, h, P_PANEL, P_EDGE, true);
  drawPowerGlyph(x + 20, y + 20, P_RED);
  pxU("关机", x + 46, y + 35, P_TEXT);
  pxText(batUsb ? "插着 USB：拔掉再插上才会开机" : "插上 USB 自动开机", x + 20, y + 66, P_TEXT, 1);
  pxText("也可以按板子背面的 RST 键", x + 20, y + 88, P_DIM, 1);
  const int bw = 120, by = y + h - 44;
  pxButton("取消", x + 20, by, bw, false, H_OFFNO);
  pxPanel(x + w - 20 - bw, by, bw, 30, P_RED, P_RED, true);
  pxText("关机", x + w - 20 - bw + (bw - pxW("关机", 1)) / 2, by + 20, P_BG, 1);
  setHit(x + w - 20 - bw, by - 4, bw, 38, H_OFFYES);
  setHit(x, y, w, h - 48, H_NONE);  // 点框里空白处不取消
}

// 齿轮（首页状态栏，16×16）
// 首页状态栏的齿轮：6 个齿（上下各一，斜上斜下各二，间隔 60°），16×16，每格 1px，和旁边 16px 的字一样高
void drawGearBadge(int x, int y) {  // 线框齿轮，11×11 格、每格 2px，和产品标的线宽一致
  static const char *g[11] = {
    "...#####...",
    "..##...##..",
    "###.....###",
    "#...###...#",
    "#..#...#..#",
    "##.#...#.##",
    "#..#...#..#",
    "#...###...#",
    "###.....###",
    "..##...##..",
    "...#####...",
  };
  for (int r = 0; r < 11; r++)
    for (int c = 0; c < 11; c++)
      if (g[r][c] == '#') gfx->fillRect(x + c * 2, y + r * 2, 2, 2, P_TEXT);
}

// ---------- 整页 ----------
void drawSettings(uint32_t now) {
  gfx->fillScreen(P_BG);
  setHitN = 0;
  if (setSec == 5) setSec = 1;  // 旧编号「电脑」：并进了「连接」
  int y = SET_TOP + 6 - setScroll[setSec];
  int h = 0;
  switch (setSec) {
    case 0: h = drawSoundPane(y); break;
    case 1: h = drawPcPane(y, now); h += drawWifiPane(y + h, now); break;  // 连接：先电脑，再 Wi-Fi
    case 2: h = drawDisplayPane(y); break;
    case 3: h = drawRadarPane(y); break;
    case 6: h = drawAgentPane(y); break;
    default: h = drawAboutPane(y); break;
  }
  setContentH[setSec] = h;
  pxScrollbar(476, SET_TOP + 4, 272 - SET_TOP - 8, 272 - SET_TOP - 6, h, setScroll[setSec]);  // 内容比一屏长：右边细滚动条
  // 标题栏盖住滚出去的内容
  gfx->fillRect(SET_SB, 0, 480 - SET_SB, SET_TOP, P_BG);
  pxU(SEC_NAME[setSec], SET_PX + 2, 28, P_TEXT);
  for (int x = SET_SB + 4; x < 480; x += 4) gfx->fillRect(x, SET_TOP - 2, 2, 2, P_GRID);
  drawSidebar();
  if (offAsk) drawPowerOffAsk();
}

// 调试 / 截图：{"t":"ui","sy":120} 把当前分区滚到 120px，{"t":"ui","diag":1} 展开诊断
void settingsDebug(int sy, int diag) {
  if (sy >= 0) setScroll[setSec == 5 ? 1 : setSec] = sy;
  if (diag >= 0) setDiagOpen = diag == 1;
}

void settingsDrag(int dy) {
  int maxS = max(0, setContentH[setSec] - (272 - SET_TOP - 6));
  setScroll[setSec] = constrain(setScroll[setSec] - dy, 0, maxS);
}

void slideTo(int x) {
  int v = constrain((x - SLIDE_X - 5) * 100 / (SLIDE_W - 10), 0, 100);
  if (setSlider == H_VOL) {
    spkVol = v;
    spkMute = false;  // 拖音量即取消静音（同 macOS）
  } else if (setSlider == H_BRIGHT) {
    cfgBright = max(10, v);
  }
}

// 按下：落在滑块上就接管之后的移动
bool settingsDown(int x, int y) {
  int id = setHitAt(x, y);
  if (id != H_VOL && id != H_BRIGHT) return false;
  setSlider = id;
  slideTo(x);
  return true;
}

void settingsSlide(int x) { slideTo(x); }

void settingsUp() {
  if (setSlider == H_VOL) {
    spkSetVolume(spkVol);
    sfxTone(988, 90, 0.3f, 0);  // 松手试听一声（不受提示音开关影响）
  }
  setSlider = 0;
  settingsSave();
}

void settingsTap(int x, int y) {
  int id = setHitAt(x, y);
  if (id == H_OFFNO || id == H_OFFYES) {  // 确认框的编号比 H_WSCAN 大，要排在 Wi-Fi 那条分支前面
    offAsk = false;
    if (id == H_OFFYES) powerOff();
  } else if (id == H_HOME) {
    offAsk = false;
    setScreen(SCR_HOME);
  } else if (id >= H_SEC0 && id < H_SEC0 + 7) {  // 分区编号到 6；SEC_N 是侧栏条数，不是最大编号 + 1
    setSec = id - H_SEC0;
    setScroll[setSec] = 0;
    settingsOpen();
  } else if (id >= H_PC0 && id < H_PC0 + NET_HOSTS) {
    pcSel = pcSel == id - H_PC0 ? -1 : id - H_PC0;
  } else if (id == H_PCADD) {
    netPairWindow(!pairOpen());
  } else if (id == H_PCALLOW || id == H_PCDENY) {
    netPairAnswer(id == H_PCALLOW);
  } else if (id == H_PCPREF) {
    netTogglePref(pcSel);
  } else if (id == H_PCDEL) {
    netRemoveHost(pcSel);
    pcSel = -1;
  } else if (id >= H_AG0 && id < H_AG0 + AG_N) {
    int a = id - H_AG0;
    if (!cfgAgOn[a] || agEnabledN() > 1) {  // 最后一个不能关
      cfgAgOn[a] = !cfgAgOn[a];
      agNormalize();
      settingsSave();
    }
  } else if (id >= H_WSCAN) {
    wifiHit(id);
  } else if (id == H_MUTE) {
    spkMute = !spkMute;
    settingsSave();
  } else if (id == H_SFX) {
    cfgSfx = !cfgSfx;
    settingsSave();
    if (cfgSfx) sfxPlay("done");
  } else if (id == H_VOICE) {
    cfgVoice = !cfgVoice;
    settingsSave();
  } else if (id >= H_DSEC0 && id < H_DSEC0 + 4) {
    cfgDoneSec = DSEC_OPT[id - H_DSEC0];
    settingsSave();
  } else if (id == H_MREACT) {
    cfgMicReact = !cfgMicReact;
    settingsSave();
  } else if (id >= H_SLEEP0 && id < H_SLEEP0 + 4) {
    const int v[4] = {5, 15, 30, 0};
    cfgSleepMin = v[id - H_SLEEP0];
    settingsSave();
  } else if (id == H_NIGHT) {
    cfgNightDim = !cfgNightDim;
    settingsSave();
  } else if (id == H_MICPAUSE) {
    cfgMicPause = !cfgMicPause;
    settingsSave();
  } else if (id == H_RSEAT) {
    cfgRadarSeat = !cfgRadarSeat;
    settingsSave();
  } else if (id == H_PRIV) {
    cfgPrivacy = !cfgPrivacy;
    settingsSave();
  } else if (id == H_SEATCAL) {
    if (!calibUntil) seatCalibStart();
  } else if (id == H_SEATCLR) {
    seatCalibClear();
  } else if (id == H_ROPEN) {
    setScreen(SCR_RADAR);
  } else if (id == H_MMUTE) {
    cfgMeetMute = !cfgMeetMute;
    settingsSave();
  } else if (id == H_GREET) {
    cfgGreet = !cfgGreet;
    settingsSave();
  } else if (id == H_DIAG) {
    setDiagOpen = !setDiagOpen;
  } else if (id == H_POWEROFF) {
    offAsk = true;

  } else if (id == H_CLOCK) {
    cfgClock = !cfgClock;
    settingsSave();
  } else if (id == H_ACCT) {
    cfgShowAcct = !cfgShowAcct;
    mrListDirty = true;  // 路由列表是缓存图，账号打不打码要重画
    settingsSave();
  }
}
