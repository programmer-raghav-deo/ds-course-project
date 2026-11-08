#include <windows.h>
#include <vector>
#include <queue>
#include <tuple>
#include <string>

// Constants for our Grid
const int GRID_SIZE = 20;
const int CELL_SIZE = 30;
const int WINDOW_WIDTH = GRID_SIZE * CELL_SIZE + 16; 
const int WINDOW_HEIGHT = GRID_SIZE * CELL_SIZE + 80; // Extra room for instructions

// Data Structures mapping directly to Syllabus Unit 6
enum CellType { EMPTY, WALL, START, END, VISITED, PATH };

struct Cell {
    int row, col;
    CellType type = EMPTY;
    bool visited = false;
    std::pair<int, int> parent = {-1, -1};
    int dist = 1e9; // Used for Dijkstra
};

// Global State
std::vector<std::vector<Cell>> grid;
int startRow = 2, startCol = 2;
int endRow = GRID_SIZE - 3, endCol = GRID_SIZE - 3;

void InitGrid() {
    grid.assign(GRID_SIZE, std::vector<Cell>(GRID_SIZE));
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            grid[r][c].row = r;
            grid[r][c].col = c;
            grid[r][c].type = EMPTY;
        }
    }
    grid[startRow][startCol].type = START;
    grid[endRow][endCol].type = END;
}

void ResetPathState() {
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            grid[r][c].visited = false;
            grid[r][c].parent = {-1, -1};
            grid[r][c].dist = 1e9;
            if (grid[r][c].type == VISITED || grid[r][c].type == PATH) {
                grid[r][c].type = EMPTY;
            }
        }
    }
}

std::vector<std::pair<int, int>> GetNeighbors(int r, int c) {
    std::vector<std::pair<int, int>> neighbors;
    int dr[] = {-1, 1, 0, 0};
    int dc[] = {0, 0, -1, 1};
    for (int i = 0; i < 4; ++i) {
        int nr = r + dr[i], nc = c + dc[i];
        if (nr >= 0 && nr < GRID_SIZE && nc >= 0 && nc < GRID_SIZE) {
            neighbors.push_back(std::make_pair(nr, nc));
        }
    }
    return neighbors;
}

bool RunBFS() {
    ResetPathState();
    std::queue<std::pair<int, int>> q;
    
    q.push(std::make_pair(startRow, startCol));
    grid[startRow][startCol].visited = true;

    while (!q.empty()) {
        std::pair<int, int> current = q.front();
        int r = current.first;
        int c = current.second;
        q.pop();

        if (r == endRow && c == endCol) {
            std::pair<int, int> curr = grid[r][c].parent;
            while (curr.first != startRow || curr.second != startCol) {
                grid[curr.first][curr.second].type = PATH;
                curr = grid[curr.first][curr.second].parent;
            }
            return true;
        }

        std::vector<std::pair<int, int>> neighbors = GetNeighbors(r, c);
        for (size_t i = 0; i < neighbors.size(); ++i) {
            int nr = neighbors[i].first;
            int nc = neighbors[i].second;
            if (!grid[nr][nc].visited && grid[nr][nc].type != WALL) {
                grid[nr][nc].visited = true;
                grid[nr][nc].parent = std::make_pair(r, c);
                if (grid[nr][nc].type != END) grid[nr][nc].type = VISITED;
                q.push(std::make_pair(nr, nc));
            }
        }
    }
    return false;
}

bool RunDijkstra() {
    ResetPathState();
    typedef std::tuple<int, int, int> Element; // {distance, row, col}
    std::priority_queue<Element, std::vector<Element>, std::greater<Element>> pq;

    grid[startRow][startCol].dist = 0;
    pq.push(std::make_tuple(0, startRow, startCol));

    while (!pq.empty()) {
        Element top_elem = pq.top();
        int d = std::get<0>(top_elem);
        int r = std::get<1>(top_elem);
        int c = std::get<2>(top_elem);
        pq.pop();

        if (d > grid[r][c].dist) continue;

        if (r == endRow && c == endCol) {
            std::pair<int, int> curr = grid[r][c].parent;
            while (curr.first != startRow || curr.second != startCol) {
                grid[curr.first][curr.second].type = PATH;
                curr = grid[curr.first][curr.second].parent;
            }
            return true;
        }

        std::vector<std::pair<int, int>> neighbors = GetNeighbors(r, c);
        for (size_t i = 0; i < neighbors.size(); ++i) {
            int nr = neighbors[i].first;
            int nc = neighbors[i].second;
            if (grid[nr][nc].type != WALL) {
                int weight = 1; // Uniform weight for grid
                if (grid[r][c].dist + weight < grid[nr][nc].dist) {
                    grid[nr][nc].dist = grid[r][c].dist + weight;
                    grid[nr][nc].parent = std::make_pair(r, c);
                    if (grid[nr][nc].type != END) grid[nr][nc].type = VISITED;
                    pq.push(std::make_tuple(grid[nr][nc].dist, nr, nc));
                }
            }
        }
    }
    return false;
}

// We use WNDCLASSA and standard ASCII functions to prevent string casting errors for beginners
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_LBUTTONDOWN:
        case WM_MOUSEMOVE: {
            // Handle mouse drawing
            if (wParam & MK_LBUTTON) {
                int x = LOWORD(lParam);
                int y = HIWORD(lParam);
                int c = x / CELL_SIZE;
                int r = y / CELL_SIZE;

                if (r >= 0 && r < GRID_SIZE && c >= 0 && c < GRID_SIZE) {
                    if (wParam & MK_SHIFT) {
                        grid[startRow][startCol].type = EMPTY;
                        startRow = r; startCol = c;
                        grid[startRow][startCol].type = START;
                    } else if (wParam & MK_CONTROL) {
                        grid[endRow][endCol].type = EMPTY;
                        endRow = r; endCol = c;
                        grid[endRow][endCol].type = END;
                    } else {
                        // Only draw wall if it's empty
                        if (grid[r][c].type == EMPTY) {
                            grid[r][c].type = WALL;
                        }
                    }
                    InvalidateRect(hwnd, NULL, FALSE); // Request a redraw
                }
            }
            return 0;
        }
        
        case WM_KEYDOWN: {
            if (wParam == 'B') {
                RunBFS();
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (wParam == 'D') {
                RunDijkstra();
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (wParam == 'C') {
                InitGrid(); // Reset entirely
                InvalidateRect(hwnd, NULL, TRUE);
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);

            // Draw the grid using GDI primitives
            for (int r = 0; r < GRID_SIZE; ++r) {
                for (int c = 0; c < GRID_SIZE; ++c) {
                    RECT rect = { c * CELL_SIZE + 1, r * CELL_SIZE + 1, 
                                 (c + 1) * CELL_SIZE, (r + 1) * CELL_SIZE };
                    HBRUSH brush = NULL;
                    
                    switch (grid[r][c].type) {
                        case START:   brush = CreateSolidBrush(RGB(0, 200, 0)); break;
                        case END:     brush = CreateSolidBrush(RGB(200, 0, 0)); break;
                        case WALL:    brush = CreateSolidBrush(RGB(50, 50, 50)); break;
                        case VISITED: brush = CreateSolidBrush(RGB(100, 150, 255)); break;
                        case PATH:    brush = CreateSolidBrush(RGB(255, 255, 0)); break;
                        default:      brush = CreateSolidBrush(RGB(240, 240, 240)); break;
                    }
                    
                    FillRect(hdc, &rect, brush);
                    DeleteObject(brush);
                }
            }

            // Draw UI Instructions at the bottom
            SetBkMode(hdc, TRANSPARENT);
            RECT textRect = { 10, GRID_SIZE * CELL_SIZE + 10, WINDOW_WIDTH, WINDOW_HEIGHT };
            std::string instructions = 
                "Left Click / Drag: Draw Wall\n"
                "Shift + Left Click: Place Start Node (Green)\n"
                "Ctrl + Left Click: Place End Node (Red)\n"
                "[B]: Run BFS   |   [D]: Run Dijkstra   |   [C]: Clear All";
            
            DrawTextA(hdc, instructions.c_str(), -1, &textRect, DT_LEFT);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    InitGrid(); // Setup graph structures

    const char* CLASS_NAME = "MazeWindow";

    WNDCLASSA wc = { };
    wc.lpfnWndProc   = WindowProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(
        0, CLASS_NAME, "Maze Path Finder - Data Structures Project",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, // Fixed size window
        CW_USEDEFAULT, CW_USEDEFAULT, WINDOW_WIDTH, WINDOW_HEIGHT,
        NULL, NULL, hInstance, NULL
    );

    if (hwnd == NULL) return 0;

    ShowWindow(hwnd, nCmdShow);

    // Standard Win32 Message Loop
    MSG msg = { };
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}