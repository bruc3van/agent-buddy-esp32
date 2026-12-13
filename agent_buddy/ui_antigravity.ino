const char *const IC_AGY8[8] = {
  "........", "...11...", "..1111..", "..1..1..", ".11..11.", ".1....1.", "11....11", "........"
};

void drawAgyPet(int x, int y, int u, int m, uint32_t now) {
  static const char *const shape[] = {
    ".........BBBB.........",
    ".......BBBBBBBB.......",
    "......BBWWWWWBBB......",
    ".....BBWWWWWWWBBB.....",
    "....GBWWWDDDDWWBBB....",
    "....GGWDDDDDDDDWBB....",
    "...GGWDDDDDDDDDDWBB...",
    "...GGWDDDDDDDDDDWBB...",
    "..GGGWDDDDDDDDDDWRRR..",
    "..GGGWWDDDDDDDDWWRRR..",
    ".YYYGGWWWWWWWWWWBRRRR.",
    ".YYYY..BBBBBBBB..RRRR.",
    "YYY.....BB..BB.....RRR",
    "Y....................R"
  };
  const uint16_t colors[] = {0x4C7F, 0x36CD, 0xFE45, 0xFAAA};
  bool poke = agyPokeUntil > now, happy = poke || m == M_DONE;
  bool rest = m == M_SLEEP || m == M_OFFLINE;
  bool work = m == M_WORKING, run = work && agyTool == "Bash";
  float phase = now / (run ? 130.0f : 370.0f);
  if (!rest) y += (int)(u * sinf(phase));
  if (happy) y -= (int)(2 * u * fabsf(sinf(now / 230.0f)));
  if (m == M_ERROR) { y += 2 * u; x += (int)(u * sinf(now / 54.0f)); }
  for (int i = 0; i < 4 && !rest; i++) {
    float angle = phase + i * 1.5707963f;
    int dx = (int)(13 * cosf(angle)), dy = (int)(9 * sinf(angle));
    if (happy) {
      int r = 8 + ((now / 60 + i * 3) % 7);
      dx = (int)(r * cosf(angle)); dy = (int)(r * sinf(angle));
    } else if (work && !run) {
      dx = 8 + (now / 60 + i * 2) % 7; dy = i * 3 - 4;
    }
    int sz = m == M_THINKING || happy ? u + u / 2 : u;
    gfx->fillRect(x + dx * u, y + dy * u, sz, sz, colors[i]);
  }
  for (int r = 0; r < 14; r++) {
    int lean = work && !run ? (12 - r) / 4 : 0;
    for (int c = 0; c < 22; c++) {
      char ch = shape[r][c];
      if (ch == '.') continue;
      uint16_t color = ch == 'W' ? P_TEXT : ch == 'D' ? 0x1085 :
                       colors[ch == 'B' ? 0 : ch == 'G' ? 1 : ch == 'Y' ? 2 : 3];
      if (m == M_OFFLINE && ch != 'D') color = P_DIM;
      if (m == M_ERROR && ch == 'W') color = P_RED;
      if (m == M_WAITING && ch == 'W' && (now / 360) % 2) color = C_YELLOW;
      gfx->fillRect(x + (c - 11 + lean) * u, y + (r - 7) * u, u, u, color);
    }
  }
  for (int side : {-1, 1}) {
    int ex = x + (side * 3 - 1 + (work && !run ? 2 : 0)) * u;
    uint16_t eye = m == M_ERROR ? P_RED : m == M_WAITING ? C_YELLOW : 0x97FF;
    if (rest || now % 3600 < 125) gfx->fillRect(ex, y, 2 * u, u, eye);
    else if (happy) {
      gfx->fillRect(ex, y - u, 2 * u, u, eye);
      gfx->fillRect(ex - u, y, u, u, eye);
      gfx->fillRect(ex + 2 * u, y, u, u, eye);
    } else gfx->fillRect(ex, y - u, 2 * u, 3 * u, eye);
  }
  if (m == M_WAITING || m == M_ERROR)
    pxText(m == M_WAITING ? "?" : "!", x + 8 * u, y - 5 * u, m == M_WAITING ? C_YELLOW : P_RED, u >= 4 ? 2 : 1);
}

void agyDock(int x, int y, int w) {
  const char *name = w >= 125 ? (agyGroup ? "AGY C/GPT" : "AGY Gemini") : (agyGroup ? "AGY C" : "AGY G");
  dockQuotaLine(name, agColor(3), agyQuota[agyGroup].h5, x, y, w);
}

void agyCardTap(int y) {
  if (y >= 46 && y < 100) agyInfo = !agyInfo;
  if ((y >= QC_Y1 && y < QC_Y1 + 68) || (y >= QC_Y2 && y < QC_Y2 + 68)) {
    if (!agyInfo) agyGroup ^= 1;
    agyInfo = false;
  }
}

void drawAntigravity(uint32_t now) {
  drawAgentPanel(3, now);
  pxText("Antigravity", 124 - pxW("Antigravity", 2) / 2, 68, P_TEXT, 2);
  String group = agyInfo ? "会话详情" : agyGroup ? "Claude / GPT" : "Gemini";
  pxText(group, 125 - pxW(group, 1) / 2, 88, agColor(3), 1);
  for (int i = -6; i <= 6; i++)
    gfx->fillRect(122 + i * 9, 224 + i * i / 12, 7, 3, abs(i) < 4 ? P_EDGE : P_GRID);
  drawAgyPet(125, agyMode == M_SLEEP ? 181 : 153, 6, agyMode, now);
  String done = "今天完成 " + String(doneTodayOf(3)) + " 个任务";
  pxText(done, 125 - pxW(done, 1) / 2, 251, P_DIM, 1);
  if (!agyInfo) {
    const AgyQuota &q = agyQuota[agyGroup];
    quotaCard(QC_Y1, "5 小时额度剩余", q.h5, q.h5r, !q.h5r && q.h5 == 0 ? "还没开始用" : "");
    quotaCard(QC_Y2, "7 天额度剩余", q.d7, q.d7r, !q.d7r && q.d7 == 0 ? "还没开始用" : "");
    return;
  }
  pxPanel(252, QC_Y1, 222, 68, P_PANEL, P_EDGE, true);
  pxMarquee(agyModel.length() ? agyModel : String("等待桌面版会话"), 264, QC_Y1 + 26, P_TEXT, 1, 198);
  String project = agProj[3].length() ? agProj[3] : agLastProj[3];
  pxMarquee(project.length() ? project : String("无工作区"), 264, QC_Y1 + 51, P_DIM, 1, 198);
  pxPanel(252, QC_Y2, 222, 68, P_PANEL, P_EDGE, true);
  pxText("上轮用量 · Token", 264, QC_Y2 + 20, P_DIM, 1);
  if (!agyIn.length()) {
    pxText("暂无数据", 264, QC_Y2 + 49, P_DIM, 1);
    return;
  }
  const char *const labels[] = {"输入", "输出", "缓存读取"};
  const String *values[] = {&agyIn, &agyOut, &agyCache};
  for (int i = 0; i < 3; i++) {
    pxText(labels[i], 264 + 66 * i, QC_Y2 + 39, P_DIM, 1);
    pxText(*values[i], 264 + 66 * i, QC_Y2 + 57, i ? P_TEXT : P_GREEN, 1);
  }
}
