#include <windows.h>
#include <ctime>
#include <cstdlib>
#include <mmsystem.h>
#include <shellapi.h>
#include <random>      // Замість srand/rand — кращий генератор випадкових чисел
#include <queue>       // Для ітеративного openCell (замість рекурсії)
#include <string>      // Для зручної роботи з рядком чіт-коду

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "shell32.lib")

// Іменовані константи замість «магічних чисел»
namespace GameConstants {
    constexpr int MAX_GRID_SIZE = 32;
    constexpr int SPECIAL_CELL_CHANCE_PERCENT = 5; // Ймовірність special-клітини, %
    constexpr int MAX_SPECIAL_PLACEMENT_ATTEMPTS = 5;

    // Рівні складності
    constexpr int EASY_SIZE = 9;
    constexpr int EASY_MINES = 10;
    constexpr int EASY_CELL_SIZE = 40;

    constexpr int HARD_SIZE = 16;
    constexpr int HARD_MINES = 40;
    constexpr int HARD_CELL_SIZE = 25;

    constexpr int IMPOSSIBLE_SIZE = 32;
    constexpr int IMPOSSIBLE_MINES = 160;
    constexpr int IMPOSSIBLE_CELL_SIZE = 25;

    constexpr int CHEAT_BUFFER_SIZE = 9;
}

using namespace GameConstants;

// Стан гри (поки що глобальний; наступний крок — зібрати в клас)
int gridSize = EASY_SIZE;
int cellSize = EASY_CELL_SIZE;
int mineCount = EASY_MINES;

bool mines[MAX_GRID_SIZE][MAX_GRID_SIZE];
bool special99[MAX_GRID_SIZE][MAX_GRID_SIZE];
bool open[MAX_GRID_SIZE][MAX_GRID_SIZE];
bool flag[MAX_GRID_SIZE][MAX_GRID_SIZE];
bool gameOver = false;
bool gameWon = false;
bool firstCellClicked = false;
bool autoMode = false;
int flagCount = 0;

std::string cheatCode; // std::string замість char[] — простіше й безпечніше

// Генератор випадкових чисел — ініціалізується один раз при старті програми
std::random_device rd;
std::mt19937 rng(rd());

/**
 * Підраховує кількість мін навколо вказаної клітини.
 * Повертає значення від 0 до 8.
 */
int countMines(int y, int x) {
    int count = 0;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int ny = y + dy, nx = x + dx;
            if (ny >= 0 && ny < gridSize && nx >= 0 && nx < gridSize) {
                if (mines[ny][nx]) count++;
            }
        }
    }
    return count;
}

/**
 * Перевіряє, чи всі сусідні клітини містять міни.
 */
bool hasAllMinesAround(int y, int x) {
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (dy == 0 && dx == 0) continue;
            int ny = y + dy, nx = x + dx;
            if (ny >= 0 && ny < gridSize && nx >= 0 && nx < gridSize) {
                if (!mines[ny][nx]) return false;
            }
        }
    }
    return true;
}

/**
 * Відкриває всі міни на полі (використовується при програші або чіт-коді).
 */
void revealAllMines() {
    for (int y = 0; y < gridSize; y++) {
        for (int x = 0; x < gridSize; x++) {
            if (mines[y][x]) {
                open[y][x] = true;
            }
        }
    }
}

/**
 * Автоматично розставляє прапорці на клітинах, де гарантовано є міни.
 * Алгоритм: якщо навколо відкритої клітини кількість закритих сусідів
 * дорівнює кількості незнайдених мін, всі вони точно містять міни.
 */
void autoSetFlags() {
    for (int y = 0; y < gridSize; y++) {
        for (int x = 0; x < gridSize; x++) {
            if (!open[y][x] || mines[y][x] || special99[y][x]) continue;

            // Перейменовано з mineCount, щоб не затіняти глобальну змінну
            int adjacentMines = countMines(y, x);
            if (adjacentMines == 0) continue;

            int closedCount = 0;
            int flaggedCount = 0;

            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dy == 0 && dx == 0) continue;
                    int ny = y + dy, nx = x + dx;
                    if (ny >= 0 && ny < gridSize && nx >= 0 && nx < gridSize) {
                        if (!open[ny][nx]) {
                            closedCount++;
                            if (flag[ny][nx]) flaggedCount++;
                        }
                    }
                }
            }

            // Якщо всі закриті клітини — це міни, ставимо прапорці
            if (closedCount > 0 && (closedCount - flaggedCount) == (adjacentMines - flaggedCount)) {
                for (int dy = -1; dy <= 1; dy++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        if (dy == 0 && dx == 0) continue;
                        int ny = y + dy, nx = x + dx;
                        if (ny >= 0 && ny < gridSize && nx >= 0 && nx < gridSize) {
                            if (!open[ny][nx] && !flag[ny][nx] && flagCount < mineCount) {
                                flag[ny][nx] = true;
                                flagCount++;
                            }
                        }
                    }
                }
            }
        }
    }
}

/**
 * Розміщує міни на полі, уникаючи клітини першого кліку.
 * Використовує std::mt19937 замість srand/rand.
 */
void initMines(int excludeY, int excludeX) {
    std::uniform_int_distribution<> distSize(0, gridSize - 1);
    std::uniform_int_distribution<> distPercent(0, 99);
    std::uniform_int_distribution<> distOffset(-1, 1);

    int placed = 0;
    while (placed < mineCount) {
        int x = distSize(rng);
        int y = distSize(rng);

        if (!mines[y][x] && !(y == excludeY && x == excludeX) && !special99[y][x]) {
            mines[y][x] = true;
            placed++;

            // З невеликою ймовірністю додаємо special-клітину поруч
            if (distPercent(rng) < SPECIAL_CELL_CHANCE_PERCENT) {
                int attempts = 0;
                while (attempts < MAX_SPECIAL_PLACEMENT_ATTEMPTS) {
                    int dy = distOffset(rng);
                    int dx = distOffset(rng);
                    if (dy == 0 && dx == 0) {
                        attempts++;
                        continue;
                    }

                    int ny = y + dy;
                    int nx = x + dx;
                    if (ny >= 0 && ny < gridSize && nx >= 0 && nx < gridSize &&
                        !special99[ny][nx] && !mines[ny][nx]) {
                        special99[ny][nx] = true;
                        break;
                    }
                    attempts++;
                }
            }
        }
    }
}

/**
 * Підраховує поточну кількість прапорців на полі.
 */
int countFlags() {
    int count = 0;
    for (int y = 0; y < gridSize; y++) {
        for (int x = 0; x < gridSize; x++) {
            if (flag[y][x]) count++;
        }
    }
    return count;
}

/**
 * Перевіряє умову перемоги: чи всі безпечні клітини відкриті.
 */
bool checkWin() {
    for (int y = 0; y < gridSize; y++) {
        for (int x = 0; x < gridSize; x++) {
            if (!mines[y][x] && !open[y][x]) {
                return false;
            }
        }
    }
    return true;
}

/**
 * Відкриває клітину та сусідні порожні клітини.
 * Використовує ітеративний підхід з чергою замість рекурсії,
 * що безпечніше для великих полів (уникаємо глибокої рекурсії).
 */
void openCell(int startY, int startX) {
    std::queue<std::pair<int, int>> toOpen;
    toOpen.push({startY, startX});

    while (!toOpen.empty()) {
        auto [y, x] = toOpen.front();
        toOpen.pop();

        if (y < 0 || y >= gridSize || x < 0 || x >= gridSize) continue;
        if (open[y][x] || flag[y][x]) continue;

        open[y][x] = true;

        if (countMines(y, x) == 0) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    toOpen.push({y + dy, x + dx});
                }
            }
        }
    }
}

/**
 * Розміщує міни навколо спеціальної клітини.
 * (Перейменовано з spawn99Mines — назва точніше відображає поведінку)
 */
void spawnMinesAroundSpecialCell(int cy, int cx) {
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            if (dy == 0 && dx == 0) continue;

            int ny = cy + dy;
            int nx = cx + dx;
            if (ny >= 0 && ny < gridSize && nx >= 0 && nx < gridSize) {
                if (!mines[ny][nx] && !special99[ny][nx]) {
                    mines[ny][nx] = true;
                }
            }
        }
    }
}

/**
 * Ініціалізує нову гру з вибраним рівнем складності.
 */
void init(int difficulty) {
    if (difficulty == EASY_MINES) {
        gridSize = EASY_SIZE;
        cellSize = EASY_CELL_SIZE;
        mineCount = EASY_MINES;
    } else if (difficulty == HARD_MINES) {
        gridSize = HARD_SIZE;
        cellSize = HARD_CELL_SIZE;
        mineCount = HARD_MINES;
    } else {
        gridSize = IMPOSSIBLE_SIZE;
        cellSize = IMPOSSIBLE_CELL_SIZE;
        mineCount = IMPOSSIBLE_MINES;
    }

    gameOver = false;
    gameWon = false;
    firstCellClicked = false;
    flagCount = 0;
    cheatCode.clear();

    for (int y = 0; y < gridSize; y++) {
        for (int x = 0; x < gridSize; x++) {
            mines[y][x] = open[y][x] = flag[y][x] = special99[y][x] = false;
        }
    }
}

/**
 * Показує діалог завершення гри і пропонує зіграти ще раз.
 */
void showEndGameDialog(HWND hwnd, const char* message, UINT icon) {
    int result = MessageBox(hwnd, message, "Minesweeper", MB_YESNO | icon);
    if (result == IDYES)
        init(mineCount);
    else
        PostMessage(hwnd, WM_CLOSE, 0, 0);
}

// --- Обробники подій (винесені з WndProc для читабельності) ---

void handleKeyPress(HWND hwnd, WPARAM wParam) {
    char key = (char)wParam;
    if (key >= 'a' && key <= 'z') key = key - 32;

    if (key >= 'A' && key <= 'Z') {
        cheatCode += key;
        if (cheatCode.length() > CHEAT_BUFFER_SIZE) {
            cheatCode = cheatCode.substr(cheatCode.length() - CHEAT_BUFFER_SIZE);
        }

        if (cheatCode.find("CHEAT") != std::string::npos) {
            revealAllMines();
            InvalidateRect(hwnd, NULL, FALSE);
        }
    }

    if (wParam == 'A' || wParam == 'a') {
        autoMode = !autoMode;
        if (autoMode && !gameOver) {
            autoSetFlags();
            InvalidateRect(hwnd, NULL, FALSE);
        }
    }
}

void handleLeftClick(HWND hwnd, LPARAM lParam) {
    if (gameOver) return;

    int x = LOWORD(lParam) / cellSize;
    int y = HIWORD(lParam) / cellSize;

    if (x < 0 || y < 0 || x >= gridSize || y >= gridSize) return;
    if (flag[y][x]) return;

    if (!firstCellClicked) {
        firstCellClicked = true;
        initMines(y, x);
    }

    if (mines[y][x]) {
        PlaySound(TEXT("boom.wav"), NULL, SND_FILENAME | SND_ASYNC);
        gameOver = true;
        showEndGameDialog(hwnd, "You lose \xF0\x9F\x92\xA5\n\nPlay again?", MB_ICONQUESTION);

    } else if (special99[y][x]) {
        spawnMinesAroundSpecialCell(y, x);
        open[y][x] = true;
        PlaySound(TEXT("boom.wav"), NULL, SND_FILENAME | SND_ASYNC);
        gameOver = true;
        showEndGameDialog(hwnd, "You unlocked MINES around! \xF0\x9F\x92\xA3\n\nPlay again?", MB_ICONQUESTION);

    } else {
        PlaySound(TEXT("open.wav"), NULL, SND_FILENAME | SND_ASYNC);
        openCell(y, x);

        if (checkWin()) {
            gameOver = true;
            gameWon = true;
            ShellExecute(NULL, "open", "victory.png", NULL, NULL, SW_SHOW);
            showEndGameDialog(hwnd, "You Won! \xF0\x9F\x8E\x89\n\nPlay again?", MB_ICONINFORMATION);
        }
    }

    InvalidateRect(hwnd, NULL, TRUE);
}

void handleRightClick(HWND hwnd, LPARAM lParam) {
    if (gameOver) return;

    int x = LOWORD(lParam) / cellSize;
    int y = HIWORD(lParam) / cellSize;

    if (x < 0 || y < 0 || x >= gridSize || y >= gridSize) return;

    if (!open[y][x]) {
        if (flag[y][x]) {
            flag[y][x] = false;
            flagCount--;
        } else {
            if (countFlags() < mineCount) {
                flag[y][x] = true;
                flagCount++;
            }
        }
        waveOutSetVolume(NULL, 0x19991999);
        PlaySound(TEXT("flag.wav"), NULL, SND_FILENAME | SND_ASYNC);
        waveOutSetVolume(NULL, 0xFFFFFFFF);
    }

    InvalidateRect(hwnd, NULL, TRUE);
}

/**
 * Рендерить ігрове поле з подвійною буферизацією.
 */
void renderGame(HDC hdc, const RECT& clientRect) {
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, clientRect.right, clientRect.bottom);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);

    // Фон
    HBRUSH bgBrush = CreateSolidBrush(RGB(50, 50, 60));
    FillRect(memDC, &clientRect, bgBrush);
    DeleteObject(bgBrush);

    HBRUSH openBrush = CreateSolidBrush(RGB(220, 220, 230));
    HBRUSH closedBrush = CreateSolidBrush(RGB(120, 130, 150));
    HPEN borderPen = CreatePen(PS_SOLID, 2, RGB(40, 40, 50));
    HPEN lightPen = CreatePen(PS_SOLID, 1, RGB(200, 200, 210));

    HFONT font1 = CreateFont(cellSize - 10, 0, 0, 0, FW_BOLD, 0, 0, 0,
                             DEFAULT_CHARSET, 0, 0, 0, 0, "Arial");
    HFONT font2 = CreateFont(cellSize - 12, 0, 0, 0, FW_BOLD, 0, 0, 0,
                             DEFAULT_CHARSET, 0, 0, 0, 0, "Arial");

    for (int y = 0; y < gridSize; y++) {
        for (int x = 0; x < gridSize; x++) {
            RECT r = { x * cellSize, y * cellSize,
                       (x + 1) * cellSize, (y + 1) * cellSize };

            SelectObject(memDC, open[y][x] ? openBrush : closedBrush);
            SelectObject(memDC, borderPen);
            Rectangle(memDC, r.left, r.top, r.right, r.bottom);

            // 3D-ефект для закритих клітин
            if (!open[y][x]) {
                SelectObject(memDC, lightPen);
                MoveToEx(memDC, r.left, r.top, NULL);
                LineTo(memDC, r.right - 2, r.top);
                MoveToEx(memDC, r.left, r.top, NULL);
                LineTo(memDC, r.left, r.bottom - 2);
            }

            if (open[y][x]) {
                if (special99[y][x]) {
                    HFONT oldFont = (HFONT)SelectObject(memDC, font1);
                    SetTextColor(memDC, RGB(255, 0, 0));
                    DrawText(memDC, "???", 3, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    SetTextColor(memDC, RGB(0, 0, 0));
                    SelectObject(memDC, oldFont);
                } else if (mines[y][x]) {
                    HFONT oldFont = (HFONT)SelectObject(memDC, font2);
                    SetTextColor(memDC, RGB(200, 50, 50));
                    DrawText(memDC, "X", 1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    SetTextColor(memDC, RGB(0, 0, 0));
                    SelectObject(memDC, oldFont);
                } else {
                    int m = countMines(y, x);
                    if (m > 0) {
                        char c = '0' + m;
                        HFONT oldFont = (HFONT)SelectObject(memDC, font1);

                        if (m == 1) SetTextColor(memDC, RGB(20, 100, 200));
                        else if (m == 2) SetTextColor(memDC, RGB(20, 150, 30));
                        else if (m == 3) SetTextColor(memDC, RGB(200, 30, 30));
                        else if (m == 4) SetTextColor(memDC, RGB(30, 40, 150));
                        else if (m == 5) SetTextColor(memDC, RGB(150, 30, 30));
                        else if (m == 6) SetTextColor(memDC, RGB(30, 130, 130));
                        else if (m >= 7) SetTextColor(memDC, RGB(50, 50, 50));

                        DrawText(memDC, &c, 1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                        SetTextColor(memDC, RGB(0, 0, 0));
                        SelectObject(memDC, oldFont);
                    }
                }
            } else if (flag[y][x]) {
                // Малюємо прапорець
                int cx = r.left + cellSize / 2;
                int cy = r.top + cellSize / 2;

                HPEN redPen = CreatePen(PS_SOLID, 3, RGB(255, 80, 80));
                HPEN oldPen = (HPEN)SelectObject(memDC, redPen);

                MoveToEx(memDC, cx, r.top + cellSize / 6, NULL);
                LineTo(memDC, cx, r.bottom - cellSize / 6);

                HBRUSH redBrush = CreateSolidBrush(RGB(255, 100, 100));
                RECT fr = { cx + 2, r.top + cellSize / 6,
                            cx + cellSize / 2 - 2, r.top + cellSize / 3 };
                FillRect(memDC, &fr, redBrush);

                SelectObject(memDC, oldPen);
                DeleteObject(redPen);
                DeleteObject(redBrush);
            }
        }
    }

    DeleteObject(font1);
    DeleteObject(font2);
    DeleteObject(openBrush);
    DeleteObject(closedBrush);
    DeleteObject(borderPen);
    DeleteObject(lightPen);

    // Копіюємо буфер на екран
    BitBlt(hdc, 0, 0, clientRect.right, clientRect.bottom, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

// --- Головна процедура вікна ---

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND:
            return TRUE;

        case WM_KEYDOWN:
            handleKeyPress(hwnd, wParam);
            break;

        case WM_LBUTTONDOWN:
            handleLeftClick(hwnd, lParam);
            break;

        case WM_RBUTTONDOWN:
            handleRightClick(hwnd, lParam);
            break;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT clientRect;
            GetClientRect(hwnd, &clientRect);
            renderGame(hdc, clientRect);
            EndPaint(hwnd, &ps);
            break;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

/**
 * Діалог вибору рівня складності.
 */
int selectDifficulty() {
    int result = MessageBox(NULL,
        "Easy (9x9, 10 mines)?",
        "Difficulty", MB_YESNO | MB_ICONQUESTION);

    if (result == IDYES) return EASY_MINES;

    result = MessageBox(NULL,
        "Hard (16x16, 40 mines)?",
        "Difficulty", MB_YESNO | MB_ICONQUESTION);

    if (result == IDYES) return HARD_MINES;

    result = MessageBox(NULL,
        "Impossible (32x32, 160 mines)?",
        "Difficulty", MB_YESNO | MB_ICONQUESTION);

    if (result == IDYES) return IMPOSSIBLE_MINES;

    return EASY_MINES;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    init(selectDifficulty());

    WNDCLASS wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "Minesweeper";

    RegisterClass(&wc);

    HWND hwnd = CreateWindow(
        "Minesweeper", "Minesweeper",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        200, 200,
        gridSize * cellSize + 16,
        gridSize * cellSize + 39,
        NULL, NULL, hInst, NULL
    );

    ShowWindow(hwnd, SW_SHOW);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
