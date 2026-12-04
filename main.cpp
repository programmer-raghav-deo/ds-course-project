#include <windows.h>
#include <vector>
#include <queue>
#include <stack>
#include <tuple>
#include <string>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <ctime>

const int GRID_SIZE = 20;
const int CELL_SIZE = 32;
const int GRID_PIXELS = GRID_SIZE * CELL_SIZE;
const int FOOTER_HEIGHT = 105;

const UINT_PTR ANIM_TIMER_ID = 1;
const UINT ANIM_INTERVAL_MS = 16;      // ~60 frames per second
const double HERO_SPEED = 0.15;        // path cells walked per frame
const int CONFETTI_MAX_FRAMES = 300;
const int JUMP_MAX_FRAMES = 150;
const double PI_VAL = 3.14159265358979323846;

enum CellType { EMPTY, WALL, START, END };

struct Cell {
    CellType type;
    bool visited;
    std::pair<int, int> parent;
    int dist;
    int visitOrder;   // position in the search's visit sequence, -1 if never visited
    int pathIndex;    // position along the final path (0 = start), -1 if not on the path
};

struct Particle {
    double x, y, vx, vy;
    int life;
    COLORREF color;
};

Cell grid[GRID_SIZE][GRID_SIZE];
int startRow = 2, startCol = 2;
int endRow = 17, endCol = 17;
std::string statusMsg = "Ready. Draw walls or press R for a random maze.";

// ---------------------------------------------------------------------------
// Animation state
// ---------------------------------------------------------------------------
std::vector<std::pair<int, int> > visitOrder;  // cells in the order the search reached them
std::vector<std::pair<int, int> > pathCells;   // start -> end (only when a path exists)
bool hasSearchResult = false;
bool pathFound = false;
double exploreProgress = 0.0;  // how many entries of visitOrder have been revealed
double exploreSpeed = 1.0;     // revealed cells per frame
double heroProgress = 0.0;     // how many path steps the explorer has walked
bool heroWalking = false;
int heroFacing = 1;            // +1 = right, -1 = left
bool celebrating = false;
int celebrateFrames = 0;
int frameCount = 0;
double scoutX = 0.0, scoutY = 0.0;  // smoothed pixel position of the search scout
std::vector<Particle> particles;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
static int R(double v) { return (int)std::floor(v + 0.5); }
static double Clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }
static double Rand01() { return std::rand() / (double)RAND_MAX; }
static double CellCenterX(int c) { return c * CELL_SIZE + CELL_SIZE / 2.0; }
static double CellCenterY(int r) { return r * CELL_SIZE + CELL_SIZE / 2.0; }

static COLORREF Mix(COLORREF a, COLORREF b, double t) {
    t = Clamp01(t);
    int r = GetRValue(a) + (int)((GetRValue(b) - GetRValue(a)) * t);
    int g = GetGValue(a) + (int)((GetGValue(b) - GetGValue(a)) * t);
    int bl = GetBValue(a) + (int)((GetBValue(b) - GetBValue(a)) * t);
    return RGB(r, g, bl);
}

// Deterministic per-cell hash so decorations do not flicker between frames.
static unsigned CellHash(int r, int c, unsigned salt) {
    unsigned h = (unsigned)r * 374761393u + (unsigned)c * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// ---------------------------------------------------------------------------
// Grid + search state
// ---------------------------------------------------------------------------
void ClearSearchState() {
    visitOrder.clear();
    pathCells.clear();
    particles.clear();
    hasSearchResult = false;
    pathFound = false;
    exploreProgress = 0.0;
    exploreSpeed = 1.0;
    heroProgress = 0.0;
    heroWalking = false;
    heroFacing = 1;
    celebrating = false;
    celebrateFrames = 0;
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            grid[r][c].visitOrder = -1;
            grid[r][c].pathIndex = -1;
        }
    }
}

void ResetSearch() {
    for (int r = 0; r < GRID_SIZE; ++r) {
        for (int c = 0; c < GRID_SIZE; ++c) {
            grid[r][c].visited = false;
            grid[r][c].parent = std::make_pair(-1, -1);
            grid[r][c].dist = 1000000000;
        }
    }
    grid[startRow][startCol].type = START;
    grid[endRow][endCol].type = END;
    ClearSearchState();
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
    ClearSearchState();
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

// Records the order in which the search reaches cells (used for the reveal animation).
void MarkVisited(int r, int c) {
    if (grid[r][c].type == START || grid[r][c].type == END) return;
    if (grid[r][c].visitOrder != -1) return;
    visitOrder.push_back(std::make_pair(r, c));
    grid[r][c].visitOrder = (int)visitOrder.size() - 1;
}

// Builds pathCells (start -> end) from parent links. Returns the number of steps.
int ReconstructPath() {
    pathCells.clear();
    std::pair<int, int> curr = std::make_pair(endRow, endCol);
    while (true) {
        pathCells.push_back(curr);
        if (curr.first == startRow && curr.second == startCol) break;
        curr = grid[curr.first][curr.second].parent;
        if (curr.first == -1) break;  // should not happen when a path was found
    }
    std::reverse(pathCells.begin(), pathCells.end());
    for (size_t i = 0; i < pathCells.size(); ++i) {
        grid[pathCells[i].first][pathCells[i].second].pathIndex = (int)i;
    }
    return (int)pathCells.size() - 1;
}

static void SpawnConfetti(int r, int c, int count) {
    static const COLORREF palette[5] = {
        RGB(255, 215, 0), RGB(230, 60, 60), RGB(60, 200, 255), RGB(255, 120, 200), RGB(120, 230, 90)
    };
    for (int i = 0; i < count; ++i) {
        Particle p;
        p.x = CellCenterX(c);
        p.y = CellCenterY(r) - 8;
        double angle = -PI_VAL / 2.0 + (Rand01() - 0.5) * 2.2;  // upward cone
        double speed = 2.0 + Rand01() * 4.0;
        p.vx = std::cos(angle) * speed;
        p.vy = std::sin(angle) * speed;
        p.life = 50 + std::rand() % 40;
        p.color = palette[std::rand() % 5];
        particles.push_back(p);
    }
}

static void BeginCelebration() {
    celebrating = true;
    celebrateFrames = 0;
    SpawnConfetti(endRow, endCol, 40);
}

// Called once a search finishes; sets up the timeline the animation plays back.
void StartSearchAnimation(bool found) {
    hasSearchResult = true;
    pathFound = found;
    int n = (int)visitOrder.size();
    exploreProgress = 0.0;
    exploreSpeed = n / 150.0;          // whole exploration takes about 2.5 seconds
    if (exploreSpeed < 0.6) exploreSpeed = 0.6;
    heroProgress = 0.0;
    heroWalking = false;
    heroFacing = 1;
    celebrating = false;
    celebrateFrames = 0;
    particles.clear();
    scoutX = CellCenterX(startCol);
    scoutY = CellCenterY(startRow);
}

// ---------------------------------------------------------------------------
// Search algorithms
// ---------------------------------------------------------------------------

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
            StartSearchAnimation(true);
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
                MarkVisited(nr, nc);
                q.push(std::make_pair(nr, nc));
            }
        }
    }
    StartSearchAnimation(false);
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
            StartSearchAnimation(true);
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
                MarkVisited(nr, nc);
                st.push(std::make_pair(nr, nc));
            }
        }
    }
    StartSearchAnimation(false);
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
            StartSearchAnimation(true);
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
                    MarkVisited(nr, nc);
                    pq.push(std::make_tuple(newDist, nr, nc));
                }
            }
        }
    }
    StartSearchAnimation(false);
    statusMsg = "Dijkstra: No path exists! (Nodes Visited: " + std::to_string(visitedCount) + ")";
}

// ---------------------------------------------------------------------------
// Animation update (called by the timer, once per frame)
// ---------------------------------------------------------------------------
static void AdvanceAnimation() {
    frameCount++;
    int n = (int)visitOrder.size();
    bool exploring = hasSearchResult && exploreProgress < n;

    if (exploring) {
        exploreProgress += exploreSpeed;
        if (exploreProgress > n) exploreProgress = n;

        // The scout glides toward the cell the search is reaching right now.
        int idx = (int)exploreProgress;
        if (idx >= n) idx = n - 1;
        double tx = CellCenterX(visitOrder[idx].second);
        double ty = CellCenterY(visitOrder[idx].first);
        scoutX += (tx - scoutX) * 0.25;
        scoutY += (ty - scoutY) * 0.25;
        heroWalking = false;
    } else if (pathFound && !pathCells.empty()) {
        int last = (int)pathCells.size() - 1;
        heroWalking = heroProgress < last;
        if (heroWalking) {
            heroProgress += HERO_SPEED;
            if (heroProgress >= last) {
                heroProgress = last;
                heroWalking = false;
                BeginCelebration();
            }
            int idx = (int)heroProgress;
            if (idx < last) {
                int dcol = pathCells[idx + 1].second - pathCells[idx].second;
                if (dcol > 0) heroFacing = 1;
                else if (dcol < 0) heroFacing = -1;
            }
        }
    } else {
        heroWalking = false;
    }

    if (celebrating && celebrateFrames < CONFETTI_MAX_FRAMES) {
        celebrateFrames++;
        if (celebrateFrames % 45 == 0) SpawnConfetti(endRow, endCol, 16);
    }

    for (size_t i = 0; i < particles.size(); ) {
        particles[i].x += particles[i].vx;
        particles[i].y += particles[i].vy;
        particles[i].vy += 0.18;     // gravity
        particles[i].vx *= 0.98;     // air drag
        particles[i].life--;
        if (particles[i].life <= 0) {
            particles[i] = particles.back();
            particles.pop_back();
        } else {
            ++i;
        }
    }
}

// ---------------------------------------------------------------------------
// Drawing primitives (GDI stock objects avoid per-call brush allocation)
// ---------------------------------------------------------------------------
static void FillRectC(HDC dc, int x1, int y1, int x2, int y2, COLORREF col) {
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, col);
    Rectangle(dc, x1, y1, x2, y2);
}

static void FillEllipseC(HDC dc, double cx, double cy, double rx, double ry, COLORREF col) {
    if (rx < 0.5) rx = 0.5;
    if (ry < 0.5) ry = 0.5;
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, col);
    Ellipse(dc, R(cx - rx), R(cy - ry), R(cx + rx), R(cy + ry));
}

static void FillPolyC(HDC dc, const POINT* pts, int n, COLORREF col) {
    SelectObject(dc, GetStockObject(NULL_PEN));
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, col);
    Polygon(dc, pts, n);
}

static void LineC(HDC dc, double x1, double y1, double x2, double y2, int width, COLORREF col) {
    HPEN pen = CreatePen(PS_SOLID, width, col);
    HPEN oldPen = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, R(x1), R(y1), NULL);
    LineTo(dc, R(x2), R(y2));
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

// ---------------------------------------------------------------------------
// Tiles
// ---------------------------------------------------------------------------
static COLORREF GrassColor(int r, int c) {
    unsigned h = CellHash(r, c, 1) % 3;
    if (h == 0) return RGB(160, 208, 112);
    if (h == 1) return RGB(170, 216, 122);
    return RGB(152, 202, 104);
}

static void DrawGrass(HDC dc, int x, int y, int r, int c) {
    COLORREF base = GrassColor(r, c);
    FillRectC(dc, x, y, x + CELL_SIZE, y + CELL_SIZE, base);

    unsigned h = CellHash(r, c, 7);
    int tx = x + 5 + (int)(h % (CELL_SIZE - 10));
    int ty = y + 12 + (int)((h >> 8) % (CELL_SIZE - 16));
    COLORREF tuft = Mix(base, RGB(40, 100, 40), 0.55);
    LineC(dc, tx, ty, tx - 2, ty - 4, 1, tuft);
    LineC(dc, tx, ty, tx, ty - 5, 1, tuft);
    LineC(dc, tx, ty, tx + 2, ty - 4, 1, tuft);

    if ((h >> 16) % 6 == 0) {  // occasional flower
        int fx = x + 6 + (int)((h >> 4) % (CELL_SIZE - 12));
        int fy = y + 6 + (int)((h >> 20) % (CELL_SIZE - 14));
        FillEllipseC(dc, fx, fy, 1.8, 1.8, RGB(255, 250, 200));
    }
}

static void DrawWall(HDC dc, int x, int y, int r) {
    COLORREF stone = RGB(110, 100, 92);
    COLORREF mortar = RGB(70, 63, 57);
    COLORREF light = RGB(150, 140, 130);
    COLORREF shade = RGB(60, 54, 50);

    FillRectC(dc, x, y, x + CELL_SIZE, y + CELL_SIZE, stone);
    int bandH = CELL_SIZE / 4;
    for (int k = 0; k < 4; ++k) {
        int y0 = y + k * bandH;
        if (k > 0) FillRectC(dc, x, y0, x + CELL_SIZE, y0 + 1, mortar);
        int jx = x + (((k + r) % 2 == 0) ? CELL_SIZE / 2 : CELL_SIZE / 4);
        FillRectC(dc, jx, y0 + 1, jx + 1, y0 + bandH, mortar);
    }
    FillRectC(dc, x, y, x + CELL_SIZE, y + 1, light);
    FillRectC(dc, x, y, x + 1, y + CELL_SIZE, light);
    FillRectC(dc, x, y + CELL_SIZE - 2, x + CELL_SIZE, y + CELL_SIZE, shade);
    FillRectC(dc, x + CELL_SIZE - 2, y, x + CELL_SIZE, y + CELL_SIZE, shade);
}

// Explored tile: fades from grass to water and emits a ripple when first reached.
static void DrawExplored(HDC dc, int x, int y, int r, int c, double age) {
    COLORREF water = Mix(GrassColor(r, c), RGB(135, 206, 250), Clamp01(age * 2.0));
    FillRectC(dc, x, y, x + CELL_SIZE, y + CELL_SIZE, water);

    if (age < 1.5 && exploreProgress < (double)visitOrder.size()) {
        double rad = std::min(age * CELL_SIZE * 0.45, CELL_SIZE / 2.0 - 2.0);
        if (rad > 0.5) {
            double cx = CellCenterX(c), cy = CellCenterY(r);
            double fade = Clamp01(1.0 - age / 1.5);
            FillEllipseC(dc, cx, cy, rad, rad, Mix(water, RGB(255, 255, 255), 0.7 * fade));
            FillEllipseC(dc, cx, cy, rad - 2.0, rad - 2.0, water);
        }
    }
}

// Path tile: turns gold as the explorer walks over it, with a pulsing sparkle.
static void DrawPathTile(HDC dc, int x, int y, int r, int c, int idx) {
    COLORREF gold = RGB(255, 215, 0);
    double t = Clamp01((heroProgress + 0.5 - idx) * 3.0);
    FillRectC(dc, x, y, x + CELL_SIZE, y + CELL_SIZE, Mix(GrassColor(r, c), gold, 0.75 * t));

    double pulse = 0.5 + 0.5 * std::sin(frameCount * 0.2 + idx * 0.9);
    FillEllipseC(dc, CellCenterX(c), CellCenterY(r), 2.5, 2.5, Mix(gold, RGB(255, 255, 255), pulse));
}

static void DrawCampfire(HDC dc, int r, int c) {
    double cx = CellCenterX(c);
    double by = CellCenterY(r) + CELL_SIZE / 2.0 - 6.0;
    double flick = std::sin(frameCount * 0.35 + r) * 1.2 + std::sin(frameCount * 0.21 + c * 1.7) * 1.0;

    FillEllipseC(dc, cx, by - 5, 12 + flick * 0.5, 9 + flick * 0.5,
                 Mix(GrassColor(r, c), RGB(255, 170, 60), 0.35));
    FillEllipseC(dc, cx - 8, by + 1, 3, 2, RGB(120, 115, 110));
    FillEllipseC(dc, cx + 8, by + 1, 3, 2, RGB(120, 115, 110));
    LineC(dc, cx - 7, by - 1, cx + 7, by - 4, 3, RGB(110, 65, 30));
    LineC(dc, cx - 7, by - 4, cx + 7, by - 1, 3, RGB(140, 85, 40));

    POINT outer[3] = { { R(cx - 5), R(by - 3) }, { R(cx + 5), R(by - 3) },
                       { R(cx + flick * 0.6), R(by - 14 - flick) } };
    FillPolyC(dc, outer, 3, RGB(255, 110, 30));
    POINT inner[3] = { { R(cx - 2.5), R(by - 3) }, { R(cx + 2.5), R(by - 3) },
                       { R(cx + flick * 0.3), R(by - 8 - flick * 0.5) } };
    FillPolyC(dc, inner, 3, RGB(255, 220, 90));
}

// Treasure chest at the goal. The glow appears once a path exists; the lid opens on arrival.
static void DrawChest(HDC dc, int r, int c) {
    double cx = CellCenterX(c);
    double cy = CellCenterY(r);
    int x = c * CELL_SIZE, y = r * CELL_SIZE;
    COLORREF wood = RGB(150, 90, 40);
    COLORREF dark = RGB(95, 55, 25);
    COLORREF gold = RGB(255, 200, 40);

    if (pathFound) {
        double pulse = 0.5 + 0.5 * std::sin(frameCount * 0.12);
        FillEllipseC(dc, cx, cy + 2, 13 + 2 * pulse, 13 + 2 * pulse,
                     Mix(GrassColor(r, c), RGB(255, 235, 120), 0.4 + 0.2 * pulse));
    }

    int left = x + 5, right = x + CELL_SIZE - 5;
    int bodyTop = y + 15, bodyBot = y + CELL_SIZE - 4;
    int lift = celebrating ? R(Clamp01(celebrateFrames / 25.0) * 6.0) : 0;

    if (lift > 0) {  // open lid reveals a dark interior with gold inside
        FillRectC(dc, left + 2, bodyTop - lift, right - 2, bodyTop, RGB(60, 30, 10));
        FillEllipseC(dc, cx, bodyTop - lift * 0.5, 6.5, 2.5, RGB(255, 215, 60));
    }

    FillRectC(dc, left, bodyTop, right, bodyBot, wood);
    FillRectC(dc, left + 3, bodyTop + 1, left + 5, bodyBot, dark);
    FillRectC(dc, right - 5, bodyTop + 1, right - 3, bodyBot, dark);
    if (lift == 0) {
        FillRectC(dc, R(cx) - 2, bodyTop + 2, R(cx) + 2, bodyTop + 6, gold);  // lock
    }

    int lidBottom = bodyTop - lift;
    FillRectC(dc, left, lidBottom - 7, right, lidBottom, Mix(wood, RGB(255, 255, 255), 0.12));
}

static void DrawCell(HDC dc, int r, int c) {
    int x = c * CELL_SIZE, y = r * CELL_SIZE;
    const Cell& cell = grid[r][c];

    if (cell.type == WALL) {
        DrawWall(dc, x, y, r);
        return;
    }

    if (cell.type == START) {
        DrawGrass(dc, x, y, r, c);
        DrawCampfire(dc, r, c);
    } else if (cell.type == END) {
        DrawGrass(dc, x, y, r, c);
        DrawChest(dc, r, c);
    } else if (pathFound && cell.pathIndex > 0 && heroProgress + 0.5 >= cell.pathIndex) {
        DrawPathTile(dc, x, y, r, c, cell.pathIndex);
    } else if (cell.visitOrder >= 0 && exploreProgress > cell.visitOrder) {
        DrawExplored(dc, x, y, r, c, exploreProgress - cell.visitOrder);
    } else {
        DrawGrass(dc, x, y, r, c);
    }

    // Thin darker edge on the right and bottom keeps the grid readable.
    COLORREF edge = Mix(GrassColor(r, c), RGB(0, 0, 0), 0.12);
    FillRectC(dc, x + CELL_SIZE - 1, y, x + CELL_SIZE, y + CELL_SIZE, edge);
    FillRectC(dc, x, y + CELL_SIZE - 1, x + CELL_SIZE, y + CELL_SIZE, edge);
}

// ---------------------------------------------------------------------------
// Characters
// ---------------------------------------------------------------------------

// Floating search scout: an orb with flapping wings that hovers over the frontier.
static void DrawScout(HDC dc, double sx, double sy) {
    double bob = std::sin(frameCount * 0.18) * 2.0;
    double cy = sy - 12 + bob;
    double glow = 8.5 + std::sin(frameCount * 0.25);

    double wing = 2.0 + 2.0 * std::fabs(std::sin(frameCount * 0.5));
    FillEllipseC(dc, sx - 8, cy, 3.5, wing, RGB(235, 250, 255));
    FillEllipseC(dc, sx + 8, cy, 3.5, wing, RGB(235, 250, 255));

    FillEllipseC(dc, sx, cy, glow + 3, glow + 3, RGB(190, 235, 255));
    FillEllipseC(dc, sx, cy, 6, 6, RGB(60, 170, 230));
    FillEllipseC(dc, sx, cy + 1.5, 2.6, 2.6, RGB(20, 40, 70));
    FillEllipseC(dc, sx - 1, cy, 0.9, 0.9, RGB(255, 255, 255));
}

// Explorer character. fx/fy is the feet position. Walk cycle, breathing idle, cheer pose.
static void DrawHero(HDC dc, double fx, double fy, int f, bool walking, bool cheer, double jump) {
    COLORREF skin = RGB(246, 206, 160);
    COLORREF tunic = RGB(40, 100, 200);
    COLORREF boots = RGB(70, 45, 30);
    COLORREF brown = RGB(150, 95, 45);
    COLORREF darkBrown = RGB(105, 62, 28);
    COLORREF eyeCol = RGB(30, 30, 40);

    double phase = walking ? frameCount * 0.45 : 0.0;
    double sw = walking ? std::sin(phase) : 0.0;
    double bob = walking ? std::fabs(std::sin(phase)) * -1.5
                         : std::sin(frameCount * 0.08) * 0.7;
    double baseY = fy + bob - jump;
    double X = fx;

    FillEllipseC(dc, X, fy + 1, 6.0 - jump * 0.3, 2.0, RGB(118, 166, 84));  // shadow

    // Legs swing in opposite directions while walking.
    double hipY = baseY - 9;
    double l1 = sw, l2 = -sw;
    LineC(dc, X - 2, hipY, X - 2 + l1 * 4, baseY - std::max(0.0, l1) * 2, 3, boots);
    LineC(dc, X + 2, hipY, X + 2 + l2 * 4, baseY - std::max(0.0, l2) * 2, 3, boots);

    // Torso and belt.
    FillEllipseC(dc, X, baseY - 13, 5.5, 6.0, tunic);
    FillRectC(dc, R(X - 5), R(baseY - 10), R(X + 5), R(baseY - 8), darkBrown);

    // Arms.
    double shY = baseY - 17;
    if (cheer) {
        double wave = std::sin(frameCount * 0.4) * 1.5;
        LineC(dc, X - 4, shY, X - 8, shY - 8 + wave, 3, tunic);
        LineC(dc, X + 4, shY, X + 8, shY - 8 - wave, 3, tunic);
        FillEllipseC(dc, X - 8, shY - 8 + wave, 2, 2, skin);
        FillEllipseC(dc, X + 8, shY - 8 - wave, 2, 2, skin);
    } else {
        double a1 = -sw * 3.0, a2 = sw * 3.0;
        LineC(dc, X - 4, shY, X - 5 + a1, shY + 7, 3, tunic);
        LineC(dc, X + 4, shY, X + 5 + a2, shY + 7, 3, tunic);
        FillEllipseC(dc, X - 5 + a1, shY + 7, 2, 2, skin);
        FillEllipseC(dc, X + 5 + a2, shY + 7, 2, 2, skin);
    }

    // Head, explorer hat, eyes (blink now and then).
    double headY = baseY - 22;
    FillEllipseC(dc, X, headY, 5.5, 5.0, skin);
    FillEllipseC(dc, X, headY - 4, 8, 2.5, brown);
    FillRectC(dc, R(X - 4), R(headY - 11), R(X + 4), R(headY - 4), brown);
    FillRectC(dc, R(X - 4), R(headY - 6), R(X + 4), R(headY - 4), darkBrown);
    if (frameCount % 220 >= 6) {
        int ex1 = R(X - 2.5 + f * 1.0), ex2 = R(X + 1.5 + f * 1.0);
        int ey = R(headY - 1);
        FillRectC(dc, ex1, ey, ex1 + 2, ey + 2, eyeCol);
        FillRectC(dc, ex2, ey, ex2 + 2, ey + 2, eyeCol);
    }
}

static void DrawQuestionBubble(HDC dc, double hx, double hy) {
    double bx = hx + 12;
    double by = hy - 40 + std::sin(frameCount * 0.15) * 2.0;
    FillEllipseC(dc, bx, by, 8, 8, RGB(255, 255, 255));
    FillEllipseC(dc, bx - 4, by + 9, 2, 2, RGB(255, 255, 255));
    SetTextColor(dc, RGB(200, 40, 40));
    TextOutA(dc, R(bx) - 4, R(by) - 10, "?", 1);
}

static void DrawParticles(HDC dc) {
    for (size_t i = 0; i < particles.size(); ++i) {
        int x = R(particles[i].x), y = R(particles[i].y);
        FillRectC(dc, x - 2, y - 2, x + 2, y + 2, particles[i].color);
    }
}

// Where the explorer stands: along the path while walking, otherwise on the start cell.
static void GetHeroPosition(double& hx, double& hy) {
    if (!pathFound || pathCells.empty()) {
        hx = CellCenterX(startCol);
        hy = CellCenterY(startRow);
        return;
    }
    int last = (int)pathCells.size() - 1;
    double p = std::min(heroProgress, (double)last);
    int idx = (int)p;
    if (idx >= last) {
        hx = CellCenterX(pathCells[last].second);
        hy = CellCenterY(pathCells[last].first);
        return;
    }
    double f = p - idx;
    double ax = CellCenterX(pathCells[idx].second), ay = CellCenterY(pathCells[idx].first);
    double bx = CellCenterX(pathCells[idx + 1].second), by = CellCenterY(pathCells[idx + 1].first);
    hx = ax + (bx - ax) * f;
    hy = ay + (by - ay) * f;
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            SetTimer(hwnd, ANIM_TIMER_ID, ANIM_INTERVAL_MS, NULL);
            break;

        case WM_TIMER:
            if (wParam == ANIM_TIMER_ID) {
                AdvanceAnimation();
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;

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
                        ClearSearchState();
                    }
                } else if (GetKeyState(VK_CONTROL) & 0x8000) {
                    if (!(r == startRow && c == startCol)) {
                        grid[endRow][endCol].type = EMPTY;
                        endRow = r; endCol = c;
                        grid[endRow][endCol].type = END;
                        ClearSearchState();
                    }
                } else {
                    if (grid[r][c].type != START && grid[r][c].type != END && grid[r][c].type != WALL) {
                        grid[r][c].type = WALL;
                        ClearSearchState();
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
                    ClearSearchState();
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

            HBRUSH bgBrush = CreateSolidBrush(RGB(250, 250, 250));
            RECT fullRect = {0, 0, totalW, totalH};
            FillRect(memDC, &fullRect, bgBrush);
            DeleteObject(bgBrush);

            // Tiles
            for (int r = 0; r < GRID_SIZE; ++r) {
                for (int c = 0; c < GRID_SIZE; ++c) {
                    DrawCell(memDC, r, c);
                }
            }

            // Characters
            bool exploring = hasSearchResult && exploreProgress < (double)visitOrder.size();
            if (exploring) {
                DrawScout(memDC, scoutX, scoutY);
            }

            double hx, hy;
            GetHeroPosition(hx, hy);
            double jump = (celebrating && celebrateFrames < JUMP_MAX_FRAMES)
                              ? std::fabs(std::sin(celebrateFrames * 0.3)) * 10.0
                              : 0.0;
            DrawHero(memDC, hx, hy + 10, heroFacing, heroWalking, celebrating, jump);

            // Footer text, drawn with the same font as before
            HFONT font = CreateFontA(16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, "Segoe UI");
            HFONT oldFont = (HFONT)SelectObject(memDC, font);
            SetBkMode(memDC, TRANSPARENT);

            if (hasSearchResult && !pathFound && !exploring) {
                DrawQuestionBubble(memDC, hx, hy + 10);
            }

            DrawParticles(memDC);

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
            KillTimer(hwnd, ANIM_TIMER_ID);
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
