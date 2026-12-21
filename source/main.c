#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <malloc.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define SOC_ALIGN      0x1000
#define SOC_BUFFERSIZE 0x100000
#define GRID_SZ        8

static u32 *SOC_buffer = NULL;
int srvSock = -1;

int dsGrid[GRID_SZ][GRID_SZ];
int pcGrid[GRID_SZ][GRID_SZ];

int mode = 0;      // 0=Menu, 1=Solo Bot, 2=PC Web Mirror
int subView = 0;   // 0=Grille de jeu, 1=Menu Chat (rapide + clavier), 2=Clavier AZERTY
int turn = 1;
int winner = 0;
int botTimer = 0;

char dsNick[24]    = "3DS_0000";
char ipStr[32]     = "0.0.0.0";
char status[64]    = "BattleShip3DS - Choose Mode";
char chatLog[96]   = "Chat: Ready!";

void placeShips(int g[GRID_SZ][GRID_SZ]) {
    memset(g, 0, sizeof(int) * GRID_SZ * GRID_SZ);
    int sizes[4] = {4, 3, 3, 2};
    for (int s = 0; s < 4; s++) {
        bool placed = false;
        while (!placed) {
            bool horiz = (rand() % 2) == 0;
            int r = rand() % GRID_SZ;
            int c = rand() % GRID_SZ;
            if (horiz && c + sizes[s] <= GRID_SZ) {
                bool ok = true;
                for (int i = 0; i < sizes[s]; i++) if (g[r][c + i] != 0) ok = false;
                if (ok) { for (int i = 0; i < sizes[s]; i++) g[r][c + i] = 1; placed = true; }
            } else if (!horiz && r + sizes[s] <= GRID_SZ) {
                bool ok = true;
                for (int i = 0; i < sizes[s]; i++) if (g[r + i][c] != 0) ok = false;
                if (ok) { for (int i = 0; i < sizes[s]; i++) g[r + i][c] = 1; placed = true; }
            }
        }
    }
}

bool allSunk(int g[GRID_SZ][GRID_SZ]) {
    for (int r = 0; r < GRID_SZ; r++)
        for (int c = 0; c < GRID_SZ; c++)
            if (g[r][c] == 1) return false;
    return true;
}

void resetBattle(void) {
    placeShips(dsGrid);
    placeShips(pcGrid);
    turn = 1;
    winner = 0;
    botTimer = 0;
    subView = 0;
}

bool fireAt(int g[GRID_SZ][GRID_SZ], int r, int c, int shooter) {
    if (r < 0 || r >= GRID_SZ || c < 0 || c >= GRID_SZ || winner != 0) return false;
    if (g[r][c] == 2 || g[r][c] == 3) return false;
    if (g[r][c] == 1) g[r][c] = 3;
    else g[r][c] = 2;

    if (allSunk(g)) winner = shooter;
    else turn = (shooter == 1) ? 2 : 1;
    return true;
}

void sendDSChat(const char* text) {
    snprintf(chatLog, sizeof(chatLog), "%s: %.65s", dsNick, text);
}
void decodeUrlMsg(const char* src, char* dst, int maxLen) {
    int j = 0;
    for (int i = 0; src[i] != '\0' && src[i] != ' ' && src[i] != '&' && j < maxLen - 1; i++) {
        if (src[i] == '+') dst[j++] = ' ';
        else if (src[i] == '%' && src[i+1] && src[i+2]) {
            char hex[3] = {src[i+1], src[i+2], '\0'};
            char ch = (char)strtol(hex, NULL, 16);
            if (ch >= 32 && ch < 127) dst[j++] = ch;
            i += 2;
        } else if ((unsigned char)src[i] >= 32 && (unsigned char)src[i] < 127) {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

void startWebServer(void) {
    if (srvSock >= 0) return;
    u32 ip = gethostid();
    struct in_addr in; in.s_addr = ip;
    strncpy(ipStr, inet_ntoa(in), sizeof(ipStr) - 1);

    srvSock = socket(AF_INET, SOCK_STREAM, 0);
    if (srvSock < 0) return;

    int opt = 1;
    setsockopt(srvSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    int flags = fcntl(srvSock, F_GETFL, 0);
    fcntl(srvSock, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(srvSock, (struct sockaddr*)&addr, sizeof(addr)) < 0 || listen(srvSock, 4) < 0) {
        close(srvSock); srvSock = -1;
        return;
    }
}

void pollWebServer(void) {
    if (srvSock < 0) return;
    struct sockaddr_in cliAddr;
    socklen_t cliLen = sizeof(cliAddr);
    int cli = accept(srvSock, (struct sockaddr*)&cliAddr, &cliLen);
    if (cli < 0) return;

    char req[1024];
    int n = recv(cli, req, sizeof(req) - 1, 0);
    if (n > 0) {
        req[n] = '\0';
        char* fPtr = strstr(req, "GET /fire?r=");
        if (fPtr && mode == 2 && turn == 2 && winner == 0) {
            int r = atoi(fPtr + 12);
            char* cPtr = strstr(fPtr, "&c=");
            int c = cPtr ? atoi(cPtr + 3) : -1;
            if (fireAt(dsGrid, r, c, 2)) {
                if (winner == 2) snprintf(status, sizeof(status), "PC Wins!");
                else snprintf(status, sizeof(status), "Your Turn (%s)!", dsNick);
            }
        }
        char* mPtr = strstr(req, "GET /chat?m=");
        if (mPtr) {
            char msg[60];
            decodeUrlMsg(mPtr + 12, msg, sizeof(msg));
            if (strlen(msg) > 0) snprintf(chatLog, sizeof(chatLog), "PC: %s", msg);
        }
        if (strstr(req, "GET /reset")) {
            resetBattle();
            snprintf(status, sizeof(status), "Rematch! Your Turn (%s)", dsNick);
        }

        char html[4096];
        int pos = snprintf(html, sizeof(html),
            "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
            "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<meta http-equiv='refresh' content='2;url=/'>"
            "<style>body{background:#121620;color:#fff;font-family:sans-serif;text-align:center;margin:10px}"
            "table{margin:8px auto;border-collapse:collapse}td{width:34px;height:34px;border:1px solid #3a4560}"
            "a{display:block;width:100%%;height:100%%;text-decoration:none;line-height:34px;color:#fff;font-weight:bold}"
            ".w{background:#1e3a5f}.m{background:#475569}.h{background:#dc2626}"
            ".chat{background:#1e2434;padding:10px;border-radius:8px;max-width:320px;margin:10px auto}"
            "input{padding:6px;width:180px;border-radius:4px;border:none}button{padding:6px 12px;background:#2563eb;color:#fff;border:none;border-radius:4px}</style></head><body>"
            "<h2>BattleShip3DS (vs %s)</h2><p><b>%s</b></p><table>", dsNick, status);

        for (int r = 0; r < GRID_SZ; r++) {
            pos += snprintf(html + pos, sizeof(html) - pos, "<tr>");
            for (int c = 0; c < GRID_SZ; c++) {
                int v = dsGrid[r][c];
                const char* cls = (v == 3) ? "h" : (v == 2) ? "m" : "w";
                const char* sym = (v == 3) ? "X" : (v == 2) ? "." : "";
                if (mode == 2 && turn == 2 && winner == 0 && v < 2) {
                    pos += snprintf(html + pos, sizeof(html) - pos, "<td class='%s'><a href='/fire?r=%d&c=%d'>%s</a></td>", cls, r, c, sym);
                } else {
                    pos += snprintf(html + pos, sizeof(html) - pos, "<td class='%s'>%s</td>", cls, sym);
                }
            }
            pos += snprintf(html + pos, sizeof(html) - pos, "</tr>");
        }

        pos += snprintf(html + pos, sizeof(html) - pos,
            "</table><div class='chat'><div>%s</div>"
            "<form action='/chat' method='get' style='margin-top:8px'>"
            "<input name='m' placeholder='Message to %s...'> <button>Send</button></form>"
            "<p><a href='/reset' style='color:#38bdf8'>[ New Match ]</a></p></div></body></html>", chatLog, dsNick);

        send(cli, html, pos, 0);
    }
    close(cli);
}

void drawChatBubbleIcon(float x, float y, u32 col, u32 bg) {
    C2D_DrawRectSolid(x, y, 0, 26, 17, col);
    C2D_DrawRectSolid(x + 4, y + 17, 0, 6, 5, col);
    C2D_DrawRectSolid(x + 5, y + 7, 0, 3, 3, bg);
    C2D_DrawRectSolid(x + 11, y + 7, 0, 3, 3, bg);
    C2D_DrawRectSolid(x + 17, y + 7, 0, 3, 3, bg);
}
int main(int argc, char* argv[]) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    SOC_buffer = (u32*)memalign(SOC_ALIGN, SOC_BUFFERSIZE);
    if (SOC_buffer) socInit(SOC_buffer, SOC_BUFFERSIZE);

    srand(osGetTime());
    snprintf(dsNick, sizeof(dsNick), "3DS_%04d", (int)(rand() % 10000));
    snprintf(chatLog, sizeof(chatLog), "Chat: Connected as %s", dsNick);

    resetBattle();
    startWebServer();

    C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget* bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    C2D_TextBuf dynBuf = C2D_TextBufNew(4096);

    u32 cBg     = C2D_Color32(18, 22, 32, 255);
    u32 cCard   = C2D_Color32(28, 34, 50, 255);
    u32 cKey    = C2D_Color32(48, 56, 78, 255);
    u32 cWater  = C2D_Color32(30, 65, 115, 255);
    u32 cShip   = C2D_Color32(34, 165, 95, 255);
    u32 cMiss   = C2D_Color32(85, 95, 115, 255);
    u32 cHit    = C2D_Color32(235, 55, 65, 255);
    u32 cCyan   = C2D_Color32(45, 195, 240, 255);
    u32 cBlue   = C2D_Color32(50, 120, 215, 255);
    u32 cOrange = C2D_Color32(215, 120, 40, 255);
    u32 cGold   = C2D_Color32(245, 195, 45, 255);
    u32 cWhite  = C2D_Color32(255, 255, 255, 255);

    const char* rowsLow[4] = {"1234567890", "azertyuiop", "qsdfghjklm", "wxcvbn,.!?"};
    const char* rowsUp[4]  = {"1234567890", "AZERTYUIOP", "QSDFGHJKLM", "WXCVBN'-:?"};
    bool maj = true;
    char kbBuf[64] = "";

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();
        touchPosition tc;
        hidTouchRead(&tc);

        if (kDown & KEY_START) break;
        pollWebServer();

        if (mode == 1 && winner == 0 && turn == 2) {
            if (++botTimer >= 25) {
                botTimer = 0;
                int r, c;
                do { r = rand() % GRID_SZ; c = rand() % GRID_SZ; } while (!fireAt(dsGrid, r, c, 2));
                if (winner == 2) snprintf(status, sizeof(status), "Bot Wins!");
                else snprintf(status, sizeof(status), "Your Turn (%s)!", dsNick);
            }
        }

        if (kDown & KEY_TOUCH) {
            if (mode == 0) {
                if (tc.px >= 30 && tc.px <= 290 && tc.py >= 65 && tc.py <= 115) {
                    mode = 1; resetBattle(); snprintf(status, sizeof(status), "Solo vs Bot - Your Turn!");
                } else if (tc.px >= 30 && tc.px <= 290 && tc.py >= 130 && tc.py <= 180) {
                    mode = 2; resetBattle(); snprintf(status, sizeof(status), "PC Mirror - Your Turn!");
                }
            } else if (subView == 0) {
                if (tc.px >= 16 && tc.px <= 184 && tc.py >= 24 && tc.py <= 192 && winner == 0 && turn == 1) {
                    int c = (tc.px - 16) / 21;
                    int r = (tc.py - 24) / 21;
                    if (fireAt(pcGrid, r, c, 1)) {
                        if (winner == 1) snprintf(status, sizeof(status), "%s Wins!", dsNick);
                        else snprintf(status, sizeof(status), (mode == 1) ? "Bot Firing..." : "PC Turn (Browser)!");
                    }
                }
                else if (tc.px >= 200 && tc.px <= 304 && tc.py >= 40 && tc.py <= 120) subView = 1;
                else if (tc.px >= 16 && tc.px <= 150 && tc.py >= 200 && tc.py <= 232) {
                    resetBattle(); snprintf(status, sizeof(status), "Rematch! Your Turn");
                } else if (tc.px >= 170 && tc.px <= 304 && tc.py >= 200 && tc.py <= 232) {
                    mode = 0; snprintf(status, sizeof(status), "BattleShip3DS - Choose Mode");
                }
            } else if (subView == 1) {
                if (tc.py >= 38 && tc.py <= 74) {
                    if (tc.px >= 15 && tc.px <= 155)      { sendDSChat("GG!"); subView = 0; }
                    else if (tc.px >= 165 && tc.px <= 305) { sendDSChat("TOUCHE!"); subView = 0; }
                } else if (tc.py >= 82 && tc.py <= 118) {
                    if (tc.px >= 15 && tc.px <= 155)      { sendDSChat("RATE!"); subView = 0; }
                    else if (tc.px >= 165 && tc.px <= 305) { sendDSChat("REVANCHE?"); subView = 0; }
                }
                else if (tc.px >= 15 && tc.px <= 305 && tc.py >= 130 && tc.py <= 172) {
                    kbBuf[0] = '\0'; maj = true; subView = 2;
                }
                else if (tc.px >= 80 && tc.px <= 240 && tc.py >= 186 && tc.py <= 224) subView = 0;
            } else if (subView == 2) {
                int len = strlen(kbBuf);
                if (tc.py >= 45 && tc.py <= 190 && tc.px >= 5 && tc.px <= 315) {
                    int r = (tc.py - 45) / 37, c = (tc.px - 5) / 31;
                    if (r >= 0 && r < 4 && c >= 0 && c < 10 && len < 55) {
                        const char* src = maj ? rowsUp[r] : rowsLow[r];
                        kbBuf[len] = src[c]; kbBuf[len + 1] = '\0'; maj = false;
                    }
                } else if (tc.py >= 195 && tc.py <= 233) {
                    if (tc.px >= 5 && tc.px <= 55) maj = !maj;
                    else if (tc.px >= 60 && tc.px <= 155 && len < 55) { kbBuf[len] = ' '; kbBuf[len + 1] = '\0'; }
                    else if (tc.px >= 160 && tc.px <= 210 && len > 0) kbBuf[len - 1] = '\0';
                    else if (tc.px >= 215 && tc.px <= 262) subView = 0;
                    else if (tc.px >= 267 && tc.px <= 315) { if (len > 0) sendDSChat(kbBuf); subView = 0; }
                }
            }
        }
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(dynBuf);

        C2D_TargetClear(top, cBg);
        C2D_SceneBegin(top);
        C2D_DrawRectSolid(0, 0, 0, 400, 22, cCard);
        C2D_DrawRectSolid(0, 218, 0, 400, 22, cCard);

        char topInfo[85];
        snprintf(topInfo, sizeof(topInfo), "%s | http://%s:8080 | %s", dsNick, ipStr, status);
        C2D_Text tTop, tChat;
        C2D_TextParse(&tTop, dynBuf, topInfo);
        C2D_TextParse(&tChat, dynBuf, chatLog);
        C2D_TextOptimize(&tTop); C2D_TextOptimize(&tChat);

        C2D_DrawText(&tTop, C2D_WithColor, 8.0f, 4.0f, 0.5f, 0.41f, 0.41f, cCyan);
        C2D_DrawText(&tChat, C2D_WithColor, 8.0f, 222.0f, 0.5f, 0.44f, 0.44f, cGold);

        float cell = 20.0f;
        for (int r = 0; r < GRID_SZ; r++) {
            for (int c = 0; c < GRID_SZ; c++) {
                int v1 = dsGrid[r][c];
                u32 col1 = (v1 == 3) ? cHit : (v1 == 2) ? cMiss : (v1 == 1) ? cShip : cWater;
                C2D_DrawRectSolid(22.0f + c * cell, 36.0f + r * cell, 0, cell - 2, cell - 2, col1);

                int v2 = pcGrid[r][c];
                u32 col2 = (v2 == 3) ? cHit : (v2 == 2) ? cMiss : cWater;
                C2D_DrawRectSolid(218.0f + c * cell, 36.0f + r * cell, 0, cell - 2, cell - 2, col2);
            }
        }

        C2D_TargetClear(bot, cBg);
        C2D_SceneBegin(bot);

        if (mode == 0) {
            C2D_Text tH, tM1, tM2, tIp;
            C2D_TextParse(&tH, dynBuf, "BattleShip3DS");
            C2D_TextParse(&tM1, dynBuf, "VS BOT (SOLO)");
            C2D_TextParse(&tM2, dynBuf, "VS PC (WEB MIRROR)");
            char ipHint[64]; snprintf(ipHint, sizeof(ipHint), "Nick: %s | http://%s:8080", dsNick, ipStr);
            C2D_TextParse(&tIp, dynBuf, ipHint);
            C2D_TextOptimize(&tH); C2D_TextOptimize(&tM1); C2D_TextOptimize(&tM2); C2D_TextOptimize(&tIp);

            C2D_DrawText(&tH, C2D_WithColor | C2D_AlignCenter, 160.0f, 20.0f, 0.5f, 0.80f, 0.80f, cCyan);
            C2D_DrawRectSolid(30, 65, 0, 260, 50, cShip);   C2D_DrawText(&tM1, C2D_WithColor | C2D_AlignCenter, 160.0f, 80.0f, 0.5f, 0.60f, 0.60f, cWhite);
            C2D_DrawRectSolid(30, 130, 0, 260, 50, cWater); C2D_DrawText(&tM2, C2D_WithColor | C2D_AlignCenter, 160.0f, 145.0f, 0.5f, 0.60f, 0.60f, cWhite);
            C2D_DrawText(&tIp, C2D_WithColor | C2D_AlignCenter, 160.0f, 200.0f, 0.5f, 0.45f, 0.45f, cGold);
        } else if (subView == 0) {
            C2D_Text tFire, tChatLbl, tRe, tMn;
            C2D_TextParse(&tFire, dynBuf, "Tap grid to fire:");
            C2D_TextParse(&tChatLbl, dynBuf, "CHAT");
            C2D_TextParse(&tRe, dynBuf, "REMATCH"); C2D_TextParse(&tMn, dynBuf, "MENU");
            C2D_TextOptimize(&tFire); C2D_TextOptimize(&tChatLbl); C2D_TextOptimize(&tRe); C2D_TextOptimize(&tMn);

            C2D_DrawText(&tFire, C2D_WithColor, 16.0f, 6.0f, 0.5f, 0.46f, 0.46f, cWhite);
            for (int r = 0; r < GRID_SZ; r++) {
                for (int c = 0; c < GRID_SZ; c++) {
                    int v = pcGrid[r][c];
                    u32 col = (v == 3) ? cHit : (v == 2) ? cMiss : cWater;
                    C2D_DrawRectSolid(16.0f + c * 21.0f, 24.0f + r * 21.0f, 0, 19, 19, col);
                }
            }
            C2D_DrawRectSolid(200, 40, 0, 104, 80, cCard);
            drawChatBubbleIcon(239.0f, 52.0f, cCyan, cCard);
            C2D_DrawText(&tChatLbl, C2D_WithColor | C2D_AlignCenter, 252.0f, 88.0f, 0.5f, 0.55f, 0.55f, cCyan);
            C2D_DrawRectSolid(16, 200, 0, 134, 32, cShip);  C2D_DrawText(&tRe, C2D_WithColor | C2D_AlignCenter, 83, 208, 0.5f, 0.50f, 0.50f, cWhite);
            C2D_DrawRectSolid(170, 200, 0, 134, 32, cHit);  C2D_DrawText(&tMn, C2D_WithColor | C2D_AlignCenter, 237, 208, 0.5f, 0.50f, 0.50f, cWhite);
        } else if (subView == 1) {
            C2D_Text tChH, tQ1, tQ2, tQ3, tQ4, tKb, tBk;
            C2D_TextParse(&tChH, dynBuf, "Quick Chat & AZERTY Keyboard");
            C2D_TextParse(&tQ1, dynBuf, "GG!");     C2D_TextParse(&tQ2, dynBuf, "TOUCHE!");
            C2D_TextParse(&tQ3, dynBuf, "RATE!");   C2D_TextParse(&tQ4, dynBuf, "REVANCHE?");
            C2D_TextParse(&tKb, dynBuf, "CLAVIER AZERTY");
            C2D_TextParse(&tBk, dynBuf, "RETOUR");
            C2D_TextOptimize(&tChH); C2D_TextOptimize(&tQ1); C2D_TextOptimize(&tQ2);
            C2D_TextOptimize(&tQ3); C2D_TextOptimize(&tQ4); C2D_TextOptimize(&tKb); C2D_TextOptimize(&tBk);

            C2D_DrawText(&tChH, C2D_WithColor | C2D_AlignCenter, 160.0f, 12.0f, 0.5f, 0.50f, 0.50f, cCyan);
            C2D_DrawRectSolid(15, 38, 0, 140, 36, cCard);   C2D_DrawText(&tQ1, C2D_WithColor | C2D_AlignCenter, 85, 48, 0.5f, 0.50f, 0.50f, cGold);
            C2D_DrawRectSolid(165, 38, 0, 140, 36, cCard);  C2D_DrawText(&tQ2, C2D_WithColor | C2D_AlignCenter, 235, 48, 0.5f, 0.50f, 0.50f, cHit);
            C2D_DrawRectSolid(15, 82, 0, 140, 36, cCard);   C2D_DrawText(&tQ3, C2D_WithColor | C2D_AlignCenter, 85, 92, 0.5f, 0.50f, 0.50f, cCyan);
            C2D_DrawRectSolid(165, 82, 0, 140, 36, cCard);  C2D_DrawText(&tQ4, C2D_WithColor | C2D_AlignCenter, 235, 92, 0.5f, 0.50f, 0.50f, cShip);
            C2D_DrawRectSolid(15, 130, 0, 290, 42, cBlue);  C2D_DrawText(&tKb, C2D_WithColor | C2D_AlignCenter, 160, 142, 0.5f, 0.58f, 0.58f, cWhite);
            C2D_DrawRectSolid(80, 186, 0, 160, 38, cHit);   C2D_DrawText(&tBk, C2D_WithColor | C2D_AlignCenter, 160, 196, 0.5f, 0.52f, 0.52f, cWhite);
        } else {
            C2D_DrawRectSolid(8, 8, 0, 304, 30, cCard);
            char disp[80]; snprintf(disp, sizeof(disp), "%s_", kbBuf);
            C2D_Text tIn; C2D_TextParse(&tIn, dynBuf, disp); C2D_TextOptimize(&tIn);
            C2D_DrawText(&tIn, C2D_WithColor, 14.0f, 15.0f, 0.5f, 0.46f, 0.46f, cWhite);

            for (int r = 0; r < 4; r++) {
                const char* src = maj ? rowsUp[r] : rowsLow[r];
                for (int c = 0; c < 10; c++) {
                    float kx = 5.0f + c * 31.0f, ky = 45.0f + r * 37.0f;
                    C2D_DrawRectSolid(kx, ky, 0, 29, 34, cKey);
                    char ch[2] = {src[c], '\0'};
                    C2D_Text tK; C2D_TextParse(&tK, dynBuf, ch); C2D_TextOptimize(&tK);
                    C2D_DrawText(&tK, C2D_WithColor | C2D_AlignCenter, kx + 14.5f, ky + 9.0f, 0.5f, 0.55f, 0.55f, cWhite);
                }
            }
            C2D_Text tMaj, tSpc, tDel, tCan, tOk;
            C2D_TextParse(&tMaj, dynBuf, "MAJ"); C2D_TextParse(&tSpc, dynBuf, "SPACE");
            C2D_TextParse(&tDel, dynBuf, "DEL"); C2D_TextParse(&tCan, dynBuf, "X"); C2D_TextParse(&tOk, dynBuf, "OK");
            C2D_TextOptimize(&tMaj); C2D_TextOptimize(&tSpc); C2D_TextOptimize(&tDel); C2D_TextOptimize(&tCan); C2D_TextOptimize(&tOk);

            C2D_DrawRectSolid(5, 195, 0, 50, 38, maj ? cBlue : cKey); C2D_DrawText(&tMaj, C2D_WithColor | C2D_AlignCenter, 30, 206, 0.5f, 0.48f, 0.48f, cWhite);
            C2D_DrawRectSolid(60, 195, 0, 95, 38, cKey);               C2D_DrawText(&tSpc, C2D_WithColor | C2D_AlignCenter, 107.5f, 206, 0.5f, 0.48f, 0.48f, cWhite);
            C2D_DrawRectSolid(160, 195, 0, 50, 38, cOrange);           C2D_DrawText(&tDel, C2D_WithColor | C2D_AlignCenter, 185, 206, 0.5f, 0.48f, 0.48f, cWhite);
            C2D_DrawRectSolid(215, 195, 0, 47, 38, cHit);              C2D_DrawText(&tCan, C2D_WithColor | C2D_AlignCenter, 238.5f, 206, 0.5f, 0.52f, 0.52f, cWhite);
            C2D_DrawRectSolid(267, 195, 0, 48, 38, cShip);             C2D_DrawText(&tOk, C2D_WithColor | C2D_AlignCenter, 291, 206, 0.5f, 0.52f, 0.52f, cWhite);
        }

        C3D_FrameEnd(0);
    }

    if (srvSock >= 0) close(srvSock);
    if (SOC_buffer) { socExit(); free(SOC_buffer); }
    C2D_TextBufDelete(dynBuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
