#include <windows.h>
#include <vector>
#include <queue>
#include <stack>
#include <tuple>
#include <string>
#include <cstdlib>
#include <ctime>

const int GRID_SIZE = 20;
const int CELL_SIZE = 30;
const int GRID_PIXELS = GRID_SIZE * CELL_SIZE;
const int FOOTER_HEIGHT = 105;

enum CellType { EMPTY, WALL, START, END, VISITED, PATH };

struct Cell {
    CellType type;
    bool visited;
    std::pair<int, int> parent;
    int dist;
};

Cell grid[GRID_SIZE][GRID_SIZE];
int startRow = 2, startCol = 2;
int endRow = 17, endCol = 17;
std::string statusMsg = "Ready. Draw walls or press R for a random maze.";

void ResetSearch() {
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            grid[r][c].visited = false;
            grid[r][c].parent = std::make_pair(-1, -1);
            grid[r][c].dist = 1000000000;
            if (grid[r][c].type == VISITED || grid[r][c].type == PATH) {
                grid[r][c].type = EMPTY;
            }
        }
    }
    grid[startRow][startCol].type = START;
    grid[endRow][endCol].type = END;
}

void ClearGrid() {
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            grid[r][c].type = EMPTY;
            grid[r][c].visited = false;
            grid[r][c].parent = std::make_pair(-1, -1);
            grid[r][c].dist = 1000000000;
        }
    }
    grid[startRow][startCol].type = START;
    grid[endRow][endCol].type = END;
    statusMsg = "Grid cleared.";
}

void GenerateRandomMaze() {
    ClearGrid();
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            if ((r == startRow && c == startCol) || (r == endRow && c == endCol)) {
                continue;
            }
            if ((std::rand() % 100) < 28) { // ~28% wall density
                grid[r][c].type = WALL;
            }
        }
    }
    statusMsg = "Random maze generated. Press B (BFS), F (DFS), or D (Dijkstra).";
}

std::vector<std::pair<int, int> > GetNeighbors(int r, int c) {
    std::vector<std::pair<int, int> > neighbors;
    int dr[4] = {-1, 0, 1, 0};
    int dc[4] = {0, 1, 0, -1};

    for (int i = 0; i < 4; ++i) {
        int nr = r + dr[i];
        int nc = c + dc[i];
        if (nr >= 0 && nr < GRID_SIZE && nc >= 0 && nc < GRID_SIZE) {
            neighbors.push_back(std::make_pair(nr, nc));
        }
    }
    return neighbors;
}

int ReconstructPath() {
    int length = 0;
    std::pair<int, int> curr = grid[endRow][endCol].parent;
    while (curr.first != -1 && !(curr.first == startRow && curr.second == startCol)) {
        grid[curr.first][curr.second].type = PATH;
        curr = grid[curr.first][curr.second].parent;
        length++;
    }
    return length + 1;
}

// 1. Breadth-First Search (Queue) - Guarantees Shortest Unweighted Path
void RunBFS() {
    ResetSearch();
    std::queue<std::pair<int, int> > q;
    q.push(std::make_pair(startRow, startCol));
    grid[startRow][startCol].visited = true;
    int visitedCount = 0;

    while (!q.empty()) {
        std::pair<int, int> curr = q.front();
        q.pop();
        int r = curr.first;
        int c = curr.second;

        if (r == endRow && c == endCol) {
            int pathLen = ReconstructPath();
            statusMsg = "BFS (Shortest) -> Path Length: " + std::to_string(pathLen) +
                        " | Nodes Visited: " + std::to_string(visitedCount);
            return;
        }

        std::vector<std::pair<int, int> > neighbors = GetNeighbors(r, c);
        for (size_t i = 0; i < neighbors.size(); ++i) {
            int nr = neighbors[i].first;
            int nc = neighbors[i].second;

            if (!grid[nr][nc].visited && grid[nr][nc].type != WALL) {
                grid[nr][nc].visited = true;
                grid[nr][nc].parent = std::make_pair(r, c);
                visitedCount++;
                if (grid[nr][nc].type != END) {
                    grid[nr][nc].type = VISITED;
                }
                q.push(std::make_pair(nr, nc));
            }
        }
    }
    statusMsg = "BFS: No path exists! (Nodes Visited: " + std::to_string(visitedCount) + ")";
}

// 2. Depth-First Search (Stack) - Explores Deeply (Not Guaranteed Shortest)
void RunDFS() {
    ResetSearch();
    std::stack<std::pair<int, int> > st;
    st.push(std::make_pair(startRow, startCol));
    grid[startRow][startCol].visited = true;
    int visitedCount = 0;

    while (!st.empty()) {
        std::pair<int, int> curr = st.top();
        st.pop();
        int r = curr.first;
        int c = curr.second;

        if (r == endRow && c == endCol) {
            int pathLen = ReconstructPath();
            statusMsg = "DFS (Stack) -> Path Length: " + std::to_string(pathLen) +
                        " | Nodes Visited: " + std::to_string(visitedCount);
            return;
        }

        std::vector<std::pair<int, int> > neighbors = GetNeighbors(r, c);
        for (size_t i = 0; i < neighbors.size(); ++i) {
            int nr = neighbors[i].first;
            int nc = neighbors[i].second;

            if (!grid[nr][nc].visited && grid[nr][nc].type != WALL) {
                grid[nr][nc].visited = true;
                grid[nr][nc].parent = std::make_pair(r, c);
                visitedCount++;
                if (grid[nr][nc].type != END) {
                    grid[nr][nc].type = VISITED;
                }
                st.push(std::make_pair(nr, nc));
            }
        }
    }
    statusMsg = "DFS: No path exists! (Nodes Visited: " + std::to_string(visitedCount) + ")";
}

// 3. Dijkstra's Algorithm (Min-Heap Priority Queue)
void RunDijkstra() {
    ResetSearch();
    typedef std::tuple<int, int, int> Node;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node> > pq;

    grid[startRow][startCol].dist = 0;
    pq.push(std::make_tuple(0, startRow, startCol));
    int visitedCount = 0;

    while (!pq.empty()) {
        Node topNode = pq.top();
        pq.pop();
        int d = std::get<0>(topNode);
        int r = std::get<1>(topNode);
        int c = std::get<2>(topNode);

        if (d > grid[r][c].dist) continue;

        if (r == endRow && c == endCol) {
            int pathLen = ReconstructPath();
            statusMsg = "Dijkstra -> Path Length: " + std::to_string(pathLen) +
                        " | Nodes Visited: " + std::to_string(visitedCount);
            return;
        }

        std::vector<std::pair<int, int> > neighbors = GetNeighbors(r, c);
        for (size_t i = 0; i < neighbors.size(); ++i) {
            int nr = neighbors[i].first;
            int nc = neighbors[i].second;

            if (grid[nr][nc].type != WALL) {
                int newDist = grid[r][c].dist + 1;
                if (newDist < grid[nr][nc].dist) {
                    grid[nr][nc].dist = newDist;
                    grid[nr][nc].parent = std::make_pair(r, c);
                    visitedCount++;
                    if (grid[nr][nc].type != END && grid[nr][nc].type != START) {
                        grid[nr][nc].type = VISITED;
                    }
                    pq.push(std::make_tuple(newDist, nr, nc));
                }
            }
        }
    }
    statusMsg = "Dijkstra: No path exists! (Nodes Visited: " + std::to_string(visitedCount) + ")";
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_LBUTTONDOWN:
        case WM_MOUSEMOVE: {
            if (msg == WM_MOUSEMOVE && !(wParam & MK_LBUTTON)) break;
            int x = LOWORD(lParam);
            int y = HIWORD(lParam);
            int c = x / CELL_SIZE;
            int r = y / CELL_SIZE;

            if (r >= 0 && r < GRID_SIZE && c >= 0 && c < GRID_SIZE) {
                if (GetKeyState(VK_SHIFT) & 0x8000) {
                    if (!(r == endRow && c == endCol)) {
                        grid[startRow][startCol].type = EMPTY;
                        startRow = r; startCol = c;
                        grid[startRow][startCol].type = START;
                    }
                } else if (GetKeyState(VK_CONTROL) & 0x8000) {
                    if (!(r == startRow && c == startCol)) {
                        grid[endRow][endCol].type = EMPTY;
                        endRow = r; endCol = c;
                        grid[endRow][endCol].type = END;
                    }
                } else {
                    if (grid[r][c].type != START && grid[r][c].type != END) {
                        grid[r][c].type = WALL;
                    }
                }
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        }

        case WM_RBUTTONDOWN: {
            int x = LOWORD(lParam);
            int y = HIWORD(lParam);
            int c = x / CELL_SIZE;
            int r = y / CELL_SIZE;
            if (r >= 0 && r < GRID_SIZE && c >= 0 && c < GRID_SIZE) {
                if (grid[r][c].type == WALL) {
                    grid[r][c].type = EMPTY;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            break;
        }

        case WM_KEYDOWN: {
            if (wParam == 'B') RunBFS();
            else if (wParam == 'F') RunDFS();
            else if (wParam == 'D') RunDijkstra();
            else if (wParam == 'R') GenerateRandomMaze();
            else if (wParam == 'C') ClearGrid();
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            // Double buffering to prevent screen flicker
            int totalW = GRID_PIXELS;
            int totalH = GRID_PIXELS + FOOTER_HEIGHT;
            HDC memDC = CreateCompatibleDC(hdc);
            HBITMAP memBM = CreateCompatibleBitmap(hdc, totalW, totalH);
            HBITMAP oldBM = (HBITMAP)SelectObject(memDC, memBM);

            // Fill background
            HBRUSH bgBrush = CreateSolidBrush(RGB(250, 250, 250));
            RECT fullRect = {0, 0, totalW, totalH};
            FillRect(memDC, &fullRect, bgBrush);
            DeleteObject(bgBrush);

            HPEN gridPen = CreatePen(PS_SOLID, 1, RGB(215, 215, 215));
            HPEN oldPen = (HPEN)SelectObject(memDC, gridPen);

            HBRUSH bEmpty   = CreateSolidBrush(RGB(242, 242, 242));
            HBRUSH bWall    = CreateSolidBrush(RGB(45, 45, 45));
            HBRUSH bStart   = CreateSolidBrush(RGB(0, 195, 0));
            HBRUSH bEnd     = CreateSolidBrush(RGB(210, 0, 0));
            HBRUSH bVisited = CreateSolidBrush(RGB(135, 206, 250));
            HBRUSH bPath    = CreateSolidBrush(RGB(255, 215, 0));

            for (int r = 0; r < GRID_SIZE; ++r) {
                for (int c = 0; c < GRID_SIZE; ++c) {
                    HBRUSH curBrush = bEmpty;
                    switch (grid[r][c].type) {
                        case WALL:    curBrush = bWall; break;
                        case START:   curBrush = bStart; break;
                        case END:     curBrush = bEnd; break;
                        case VISITED: curBrush = bVisited; break;
                        case PATH:    curBrush = bPath; break;
                        default:      curBrush = bEmpty; break;
                    }
                    HBRUSH oldBrush = (HBRUSH)SelectObject(memDC, curBrush);
                    Rectangle(memDC, c * CELL_SIZE, r * CELL_SIZE,
                              (c + 1) * CELL_SIZE, (r + 1) * CELL_SIZE);
                    SelectObject(memDC, oldBrush);
                }
            }

            DeleteObject(bEmpty); DeleteObject(bWall); DeleteObject(bStart);
            DeleteObject(bEnd); DeleteObject(bVisited); DeleteObject(bPath);
            SelectObject(memDC, oldPen);
            DeleteObject(gridPen);

            // Draw Instructions & Live Stats Footer
            SetBkMode(memDC, TRANSPARENT);
            HFONT font = CreateFontA(16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            HFONT oldFont = (HFONT)SelectObject(memDC, font);

            SetTextColor(memDC, RGB(0, 90, 180));
            TextOutA(memDC, 10, GRID_PIXELS + 8, statusMsg.c_str(), (int)statusMsg.length());

            SetTextColor(memDC, RGB(30, 30, 30));
            std::string line1 = "Mouse: Left-Drag = Wall | Right-Click = Erase | Shift+Click = Start | Ctrl+Click = End";
            std::string line2 = "Keys: [B] BFS (Shortest)   [F] DFS (Stack)   [D] Dijkstra   [R] Random Maze   [C] Clear";
            TextOutA(memDC, 10, GRID_PIXELS + 36, line1.c_str(), (int)line1.length());
            TextOutA(memDC, 10, GRID_PIXELS + 60, line2.c_str(), (int)line2.length());

            SelectObject(memDC, oldFont);
            DeleteObject(font);

            BitBlt(hdc, 0, 0, totalW, totalH, memDC, 0, 0, SRCCOPY);
            SelectObject(memDC, oldBM);
            DeleteObject(memBM);
            DeleteDC(memDC);

            EndPaint(hwnd, &ps);
            break;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    std::srand((unsigned int)std::time(NULL));
    ClearGrid();

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "MazePathFinderClass";
    RegisterClassA(&wc);

    RECT rect = {0, 0, GRID_PIXELS, GRID_PIXELS + FOOTER_HEIGHT};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rect, style, FALSE);

    HWND hwnd = CreateWindowA("MazePathFinderClass", "Maze Path Finder - Data Structures Project",
                              style, CW_USEDEFAULT, CW_USEDEFAULT,
                              rect.right - rect.left, rect.bottom - rect.top,
                              NULL, NULL, hInstance, NULL);

    ShowWindow(hwnd, nCmdShow);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}