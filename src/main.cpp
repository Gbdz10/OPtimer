#include "raylib.h"
#include <vector>
#include <string>
#include <cmath>
#include <atomic>
#include <thread>
#include <chrono>
#include <algorithm>
#include <fstream>
#include <filesystem>
#include <cstdlib>

// Center text on X
static void DrawCentered(const char* text, int centerX, int y, int size, Color color) {
    int w = MeasureText(text, size);
    DrawText(text, centerX - w / 2, y, size, color);
}

// Stats file in user data folder (not the install folder)
static std::string GetStatsFile() {
#ifdef _WIN32
    const char* base = getenv("APPDATA");
    std::string dir = std::string(base ? base : ".") + "/OPtimer";
#else
    const char* base = getenv("HOME");
    std::string dir = std::string(base ? base : ".") + "/.local/share/OPtimer";
#endif
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);   // no exception on failure
    return dir + "/stats.txt";
}

double totalFocusTime = 0;
double totalBreakTime = 0;
int    totalSessions  = 0;

void LoadStats() {
    std::ifstream file(GetStatsFile());

    double focus = 0, rest = 0;
    int sessions = 0;

    if (file >> focus >> rest >> sessions) {
        totalFocusTime = focus;
        totalBreakTime = rest;
        totalSessions = sessions;
    }
}

void SaveStats() {
    std::ofstream file(GetStatsFile());
    if (!file) return;

    file << totalFocusTime << '\n'
         << totalBreakTime << '\n'
         << totalSessions;
}

double GetAverageSessionTime() {
    return totalSessions > 0
         ? totalFocusTime / totalSessions : 0;
}

void DrawStats() {
    DrawCentered("STATISTICS", 210, 65, 30, WHITE);

    const int fontSize = 20;
    const int startY = 160;
    const int lineGap = 55;

    DrawText(TextFormat("Total Focus Time: %.1f min", totalFocusTime / 60.0),
             45, startY, fontSize, WHITE);

    DrawText(TextFormat("Total Break Time: %.1f min", totalBreakTime / 60.0),
             45, startY + lineGap, fontSize, WHITE);

    DrawText(TextFormat("Total Sessions: %d", totalSessions),
             45, startY + lineGap * 2, fontSize, WHITE);

    DrawText(TextFormat("Average Session: %.1f min",
                        GetAverageSessionTime() / 60.0),
             45, startY + lineGap * 3, fontSize, WHITE);
    
    DrawCentered("About this app", 210, 530, 30, WHITE);
    DrawCentered("OPtimer - Open source Pomodoro timer", 210, 590, 18, WHITE);
    DrawCentered("by Gbeo68, ChatGPT and Claude", 210, 650, 15, WHITE);
}

// Confetti shown when all tasks are done
struct Confetti {
    Vector2 pos, vel;
    float rot, spin, size;
    Color color;
};

std::vector<Confetti> confetti;

void ConfettiStart(int n = 180) {
    Color colors[] = {RED, ORANGE, YELLOW, GREEN, SKYBLUE, BLUE, PURPLE, PINK};

    for (int i = 0; i < n; i++)
        confetti.push_back({
            {(float)GetRandomValue(0, GetScreenWidth()), (float)GetRandomValue(-300, 0)},
            {(float)GetRandomValue(-180, 180), (float)GetRandomValue(100, 400)},
            (float)GetRandomValue(0, 360), (float)GetRandomValue(-300, 300),
            (float)GetRandomValue(5, 12), colors[GetRandomValue(0, 7)]
        });
}

void ConfettiUpdate() {
    float dt = GetFrameTime();

    for (auto& p : confetti) {
        p.pos.x += (p.vel.x + sinf(p.rot * DEG2RAD) * 50) * dt;
        p.pos.y += p.vel.y * dt;
        p.vel.y += 350 * dt;
        p.rot += p.spin * dt;
    }

    confetti.erase(std::remove_if(confetti.begin(), confetti.end(),
        [](const Confetti& p) { return p.pos.y > GetScreenHeight() + 30; }),
        confetti.end());
}

void ConfettiDraw() {
    for (auto& p : confetti) {
        float w = fabsf(cosf(p.rot * DEG2RAD)) * p.size;
        DrawRectanglePro({p.pos.x, p.pos.y, w, p.size * 1.8f},
                         {w / 2, p.size / 2}, p.rot, p.color);
    }
}

// Blinking text cursor
static bool CursorVisible() {
    return fmod(GetTime(), 1.0) < 0.5;
}

enum Mode { POMODORO = 0, SHORT_BREAK, LONG_BREAK };

static const char* kLabels[3] = {"Pomodoro", "Short Break", "Long Break"};
int kDurations[3] = {25 * 60, 5 * 60, 15 * 60};

// Chime runs on a worker thread
static Sound gChime;
static std::atomic<int> gTimerGen{0};

static void ChimeWorker(int myGen, double seconds) {
    auto deadline = std::chrono::steady_clock::now()
                  + std::chrono::duration<double>(seconds);
    while (gTimerGen.load() == myGen) {
        if (std::chrono::steady_clock::now() >= deadline) {
            if (gTimerGen.load() == myGen) PlaySound(gChime);
            return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

int main() {

    LoadStats();

    const int screenW = 420;
    const int screenH = 700;

    InitWindow(screenW, screenH, "OPtimer");
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);

    InitAudioDevice();
    gChime            = LoadSound("assets/chime.wav");

    Sound click       = LoadSound("assets/click.wav");
    Sound click2      = LoadSound("assets/click2.wav");
    Sound click3      = LoadSound("assets/click3.wav");
    Sound confettiSnd = LoadSound("assets/confetti.wav");

    const char* ambientFiles[] = {"assets/forest.ogg", "assets/rain.ogg", "assets/fire.ogg"};
    int ambientIcons[] = {0xe9bd, 0xe92b, 0xe919};
    Music tracks[3];
    for (int i = 0; i < 3; i++) {
        tracks[i] = LoadMusicStream(ambientFiles[i]);
        if (IsMusicValid(tracks[i])) {
            tracks[i].looping = true;
            SetMusicVolume(tracks[i], 0.8f);
        }
    }

    SetMusicVolume(tracks[2], 1.5f);
    int track = 0;

    int iconCodepoints[] = {0xe986 /*lock*/, 0xea02 /*unlock*/, 0xe9e7 /*light*/, 0xe9b8 /*moon*/, 0xe9e6 /*stop*/, 0xe97a /*info*/, 0xe9bd /*music*/, 0xe9a8 /*play*/, 0xe99c /*pause*/, 0xe9bd, 0xe92b, 0xe919};
    Font iconFont = LoadFontEx("assets/feather.ttf", 22, iconCodepoints, sizeof(iconCodepoints) / sizeof(int));

    // default states
    Mode mode = POMODORO;
    double endTime = 0.0;

    float remaining = (float)kDurations[mode];
    float sessionDuration = remaining;

    bool running    = false;
    bool lock       = true;
    bool sesStarted = false;

    bool dark    = false;
    bool info    = false;
    bool musicOn = false;
    int session  = 1;
    
    // colors palette
    const Color bg_1      = {175, 74,  73,  255};
    const Color bg_2      = {43,  115, 121, 255};
    const Color bg_3      = {48,  106, 149, 255};
    const Color tab_1     = {156, 78,  78,  255};
    const Color tab_2     = {59,  109, 115, 255};
    const Color tab_3     = {61,  103, 136, 255};
    const Color card_1    = {184, 92,  91,  255};
    const Color card_2    = {68,  129, 135, 255};
    const Color card_3    = {73,  121, 159, 255};
    const Color softWhite = {255, 255, 255, 170};
    const Color bg_d      = {1,   1,   0,   255};
    const Color tab_d     = {22,  22,  22,  255};
    const Color card_d    = {26,  26,  27,  255};

    Rectangle startBtn    = {(float)(screenW / 2 - 100), 250, 200, 60};
    Rectangle optMinus    = {40,  260, 50,  40};
    Rectangle optPlus     = {330, 260, 50,  40};
    Rectangle lockTimer   = {20,  340, 45,  38};
    Rectangle stop        = {130, 340, 45,  38};
    Rectangle plusBtn     = {340, 512, 36,  36};
    Rectangle inputBox    = {35,  580, 350, 44};
    Rectangle taskCard    = {35,  580, 350, 56};
    Rectangle doneBtn     = {305, 592, 70,  32};
    Rectangle darkMode    = {75,  340, 45,  38};
    Rectangle infoBtn     = {355, 340, 45,  38};
    Rectangle musicBtn    = {255, 340, 90,  38};
    Rectangle musicCtrl   = {260, 344, 40,  30};
    Rectangle backBtn     = {15,  20,  40,  36};
    Rectangle resetBtn    = {120, 400, 180, 40};
    int resetClicks = 0;

    // main timer background
    Rectangle card = {20, 20, 380, 310};

    // 3 mode tabs
    Rectangle tabRects[3];
    for (int i = 0; i < 3; i++) {
        tabRects[i] = Rectangle{(float)(26 + i * 125), 25, 118, 36};
    }

    std::vector<std::string> tasks;
    bool addingTask = false;

    std::string taskInput;
    const int kMaxTaskLen = 20;

    while (!WindowShouldClose()) {

        if (musicOn && IsMusicValid(tracks[track])) UpdateMusicStream(tracks[track]);

        // Updater
        if (running) {
            remaining = (float)(endTime - GetTime());
            if (remaining <= 0.0f) {
                remaining = 0.0f;
                running = false;
                sesStarted = false;
                if (mode == POMODORO) {
                    totalFocusTime += sessionDuration;
                    totalSessions++;
                    session++;
                } else {
                    totalBreakTime += sessionDuration;
                }

                SaveStats();
            }
        }

        // timer part
        int secs = (int)std::ceil(remaining);

        // start button bounce
        startBtn.y = running ? 253.0f : 250.0f;

        // handle left mouse click
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 mouse = GetMousePosition();

            if (info) {
                // stats screen: only back and reset are active
                if (CheckCollisionPointRec(mouse, backBtn)) {
                    PlaySound(click3);
                    info = false;
                    resetClicks = 0;
                }
                else if (CheckCollisionPointRec(mouse, resetBtn)) {
                    PlaySound(click3);
                    if (++resetClicks >= 3) {
                        totalFocusTime = 0;
                        totalBreakTime = 0;
                        totalSessions  = 0;
                        SaveStats();
                        resetClicks = 0;
                    }
                }
                else {
                    resetClicks = 0;   // click elsewhere resets the 3-click counter
                }
            }
            else if (CheckCollisionPointRec(mouse, infoBtn) && !running && !sesStarted) {
                PlaySound(click3);
                info = true;
                resetClicks = 0;
            }
            else {
                // check for mode change
                for (int i = 0; i < 3; i++) {
                    if (CheckCollisionPointRec(mouse, tabRects[i]) && !running && !sesStarted) {
                        PlaySound(click3);
                        mode = (Mode)i;
                        remaining = (float)kDurations[mode];
                        sessionDuration = remaining;
                        running = false;
                        break;
                    }
                }

                // check for start/pause
                if (CheckCollisionPointRec(mouse, startBtn)) {
                    if (remaining <= 0.0f) remaining = (float)kDurations[mode];
                    if (!running) {
                        if (!sesStarted)
                            sessionDuration = remaining;

                        endTime = GetTime() + remaining;

                        int myGen = ++gTimerGen;
                        std::thread(ChimeWorker, myGen, (double)remaining).detach();

                        sesStarted = true;
                    } else {
                        remaining = (float)(endTime - GetTime());
                        if (remaining < 0.0f) remaining = 0.0f;
                        ++gTimerGen;
                    }
                    lock = true;
                    PlaySound(click2);
                    running = !running;
                }

                // stop: only when paused
                if (CheckCollisionPointRec(mouse, stop) && !running) {
                    PlaySound(click3);
                    if (remaining != (float)kDurations[mode]) {
                        remaining = (float)kDurations[mode];
                        sessionDuration = remaining;
                    }
                    sesStarted = false;
                }

                // lock the adjust buttons by default
                if (CheckCollisionPointRec(mouse, lockTimer) && !sesStarted && !running) lock = !lock;
                if (CheckCollisionPointRec(mouse, darkMode) && !running) dark = !dark;

                // timer adjustments
                if (CheckCollisionPointRec(mouse, optPlus)) {
                    if (!lock && !running) PlaySound(click);
                    if (mode == POMODORO    && !lock && remaining <= 60*60 && !running && secs <= 55*60) remaining += 5*60;
                    if (mode == SHORT_BREAK && !lock && remaining <= 10*60 && !running && secs <= 9*60)  remaining += 1*60;
                    if (mode == LONG_BREAK  && !lock && remaining <= 20*60 && !running && secs <= 19*60) remaining += 1*60;
                }

                if (CheckCollisionPointRec(mouse, optMinus)) {
                    if (!lock && !running) PlaySound(click);
                    if (mode == POMODORO    && !lock && remaining >= 15*60 && !running && secs >= 20*60) remaining -= 5*60;
                    if (mode == SHORT_BREAK && !lock && remaining >= 3*60  && !running && secs >= 4*60)  remaining -= 1*60;
                    if (mode == LONG_BREAK  && !lock && remaining >= 15*60 && !running && secs >=16*60)  remaining -= 1*60;
                }

                // toggle add-task input
                if (CheckCollisionPointRec(mouse, plusBtn) && !running) {
                    PlaySound(click3);
                    addingTask = !addingTask;
                    taskInput.clear();
                }

                if (CheckCollisionPointRec(mouse, musicCtrl) && IsMusicValid(tracks[track])) {
                    PlaySound(click3);
                    musicOn = !musicOn;
                    if (!musicOn)                                   PauseMusicStream(tracks[track]);
                    else if (GetMusicTimePlayed(tracks[track]) > 0) ResumeMusicStream(tracks[track]);
                    else                                            PlayMusicStream(tracks[track]);
                }

                else if (CheckCollisionPointRec(mouse, musicBtn)) {
                    PlaySound(click3);
                    if (IsMusicValid(tracks[track])) StopMusicStream(tracks[track]);
                    track = (track + 1) % 3;
                    if (musicOn && IsMusicValid(tracks[track])) PlayMusicStream(tracks[track]);
                }

                // check if all tasks are done
                if (!tasks.empty() && !addingTask && CheckCollisionPointRec(mouse, doneBtn)) {
                    PlaySound(click3);
                    tasks.erase(tasks.begin());
                    if (tasks.empty()) {
                        PlaySound(confettiSnd);
                        ConfettiStart();
                    }
                }

            }
        }

        if (addingTask && !info) {
            int ch = GetCharPressed();
            while (ch > 0) {
                bool printable = ch >= 32 && ch <= 126;   // ASCII only
                if (printable && (int)taskInput.size() < kMaxTaskLen) {
                    taskInput += (char)ch;
                }
                ch = GetCharPressed();
            }

            if (IsKeyPressed(KEY_BACKSPACE) && !taskInput.empty()) taskInput.pop_back();

            if (IsKeyPressed(KEY_ENTER) && !taskInput.empty()) {
                tasks.push_back(taskInput);
                taskInput.clear();
                addingTask = false;
            }

            if (IsKeyPressed(KEY_ESCAPE)) {
                taskInput.clear();
                addingTask = false;
            }
        }

        // update confetti only when it is visible
        if (!info) ConfettiUpdate();

        BeginDrawing();

        const char* timeText = TextFormat("%02d:%02d", secs / 60, secs % 60);

        Color bgcolor = mode == POMODORO ? bg_1   : mode == SHORT_BREAK ? bg_2   : bg_3;
        Color cardbg  = mode == POMODORO ? card_1 : mode == SHORT_BREAK ? card_2 : card_3;
        Color tabsbg  = mode == POMODORO ? tab_1  : mode == SHORT_BREAK ? tab_2  : tab_3;

        if (dark) {
            bgcolor = bg_d; cardbg  = card_d; tabsbg  = tab_d;
        }

        // button colors based on running
        Color btnBg   = running ? tabsbg    : cardbg;
        Color fontBtn = running ? softWhite : WHITE;

        ClearBackground (bgcolor);

        if (info) {
            DrawStats();

            DrawRectangleRounded(backBtn, 0.3f, 8, cardbg);
            DrawCentered("<", (int)(backBtn.x + backBtn.width / 2), (int)(backBtn.y + 6), 24, WHITE);

            // reset button darkens with each click (0 to 3)
            Color resetCol = ColorLerp(cardbg, Color{120, 20, 20, 255}, resetClicks / 3.0f);
            DrawRectangleRounded(resetBtn, 0.3f, 8, resetCol);
            DrawCentered("Reset stats", (int)(resetBtn.x + resetBtn.width / 2), (int)(resetBtn.y + 11), 18, WHITE);
        } else {
            DrawRectangleRounded(card, 0.06f, 12, cardbg);

            // upper tabs
            for (int i = 0; i < 3; i++) {
                if (i == (int)mode) {
                    DrawRectangleRounded(tabRects[i], 0.25f, 8, tabsbg);
                }
                DrawCentered(kLabels[i], (int)(tabRects[i].x + tabRects[i].width / 2), (int)(tabRects[i].y + 9), 18, WHITE);
            }

            // countdown
            DrawCentered(timeText, screenW / 2, 105, 110, WHITE);

            // start/pause button with shadow
            Rectangle shadow = startBtn;
            shadow.y += 5;

            if (!running) DrawRectangleRounded(shadow, 0.1f, 8, Color{220, 220, 220, 255});
            DrawRectangleRounded(startBtn, 0.1f, 8, WHITE);
            DrawCentered(running ? "PAUSE" : "START", (int)(startBtn.x + startBtn.width / 2), (int)(startBtn.y + 16), 30, tabsbg);

            // session count and message
            DrawCentered(TextFormat("#%d", session), screenW / 2, 440, 20, softWhite);

            const char* msg;
            if (remaining <= 0.0f) msg = "Session complete!";
            else if (mode == POMODORO) msg = "Time to focus!";
            else msg = "Time for a break!";
            DrawCentered(msg, screenW / 2, 472, 24, WHITE);

            // tasks
            DrawText("Tasks", 35, 520, 24, WHITE);
            DrawRectangle(35, 565, 350, 2, WHITE);

            // adjust timer buttons
            DrawRectangleRounded(optPlus, 0.1f, 8, tabsbg);
            DrawRectangleRounded(optMinus, 0.1f, 8, tabsbg);
            DrawCentered("+", (int)(optPlus.x  + optPlus.width  / 2), (int)(optPlus.y),  45, WHITE);
            DrawCentered("-", (int)(optMinus.x + optMinus.width / 2), (int)(optMinus.y), 45, WHITE);

            // lock button
            DrawRectangleRounded(lockTimer, 0.3f, 8, btnBg);
            DrawTextCodepoint(iconFont, !lock ? 0xea02 : 0xe986, Vector2{lockTimer.x + lockTimer.width / 2 - 10, lockTimer.y + 8}, 22, fontBtn);

            DrawRectangleRounded(stop, 0.3f, 8, btnBg);
            DrawTextCodepoint(iconFont, 0xe9e6, Vector2{stop.x + stop.width / 2 - 10, stop.y + 8}, 22, fontBtn);

            DrawRectangleRounded(darkMode, 0.3f, 8, btnBg);
            DrawTextCodepoint(iconFont, dark ? 0xe9e7 : 0xe9b8 , Vector2{darkMode.x + darkMode.width / 2 - 10, darkMode.y + 8}, 22, fontBtn);

            DrawRectangleRounded(plusBtn, 0.3f, 8, cardbg);
            DrawCentered("+", (int)(plusBtn.x + plusBtn.width / 2), (int)(plusBtn.y + 2), 30, WHITE);

            DrawRectangleRounded(infoBtn, 0.3f, 8, btnBg);
            DrawTextCodepoint(iconFont, 0xe97a, Vector2{infoBtn.x + infoBtn.width / 2 - 10, infoBtn.y + 8}, 22, fontBtn);

            DrawRectangleRounded(musicBtn, 0.3f, 8, btnBg);
            DrawTextCodepoint(iconFont, ambientIcons[track], Vector2{musicBtn.x + musicBtn.width / 2 + 10, musicBtn.y + 8}, 22, fontBtn);

            DrawRectangleRounded(musicCtrl, 0.3f, 8, running ? cardbg : tabsbg);
            DrawTextCodepoint(iconFont, !musicOn ? 0xe9a8 : 0xe99c, Vector2{musicCtrl.x + musicCtrl.width / 2 - 12, musicCtrl.y + 5}, 22, WHITE);

            if (addingTask) {
                // typing box
                DrawRectangleRounded(inputBox, 0.2f, 8, cardbg);
                DrawText(taskInput.c_str(), (int)inputBox.x + 12, (int)inputBox.y + 12, 20, WHITE);
                DrawText(TextFormat("%d/%d", (int)taskInput.size(), kMaxTaskLen), (int)(inputBox.x + inputBox.width) - 60, (int)inputBox.y + 52, 14, softWhite);

                // typing cursor
                if (CursorVisible()) {
                    int textW = MeasureText(taskInput.c_str(), 20);
                    int cursorX = (int)inputBox.x + 12 + textW + 2;
                    int cursorY = (int)inputBox.y + 10;
                    DrawRectangle(cursorX, cursorY, 2, 24, WHITE);
                }
            }

            else if (!tasks.empty()) {
                // current task card
                const std::string& current = tasks.front();
                DrawRectangleRounded(taskCard, 0.2f, 8, cardbg);
                DrawText(current.c_str(), (int)taskCard.x + 14, (int)taskCard.y + 18, 20, WHITE);

                DrawRectangleRounded(doneBtn, 0.3f, 8, WHITE);
                DrawCentered("Done", (int)(doneBtn.x + doneBtn.width / 2), (int)(doneBtn.y + 7), 18, tabsbg);

                // tasks left
                int more = (int)tasks.size() - 1;
                if (more > 0) DrawCentered(TextFormat("%d more task(s) left, keep going!", more), screenW / 2, 660, 18, softWhite);
            }

            else DrawCentered("No tasks yet. Press + to add one.", screenW / 2, 600, 18, softWhite);

            ConfettiDraw();
        }

        EndDrawing();
    }

    ++gTimerGen;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    UnloadSound(gChime);

    UnloadSound(click);
    UnloadSound(click2);
    UnloadSound(click3);
    UnloadSound(confettiSnd);
    
    for (int i = 0; i < 3; i++) UnloadMusicStream(tracks[i]);

    UnloadFont(iconFont);
    CloseAudioDevice();

    CloseWindow();
    return 0;
}