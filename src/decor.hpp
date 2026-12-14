#pragma once
// Генератор декора. Чистый C++, без зависимостей от игры.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <utility>
#include <vector>

namespace decor {

struct Box { float x1, y1, x2, y2; };
struct Spike { float x, y; int dir; };                  // центр; 0 вверх, 1 вправо, 2 вниз, 3 влево
struct Shape { float x, y, w, h, rot; int color, z; };  // color = палитра * ColorCount + цвет
enum Style { NeonPink = 0, NeonBlue = 1, Ice = 2, Rock = 3, Mix = 4 };
enum Color { Fill1, Fill2, Fill3, Pattern, TopFace, SideFace, Bevel, Line, Glow1, Glow2, Glow3, Shine, Accent, ColorCount };
constexpr int PALETTES = 4;
struct Paint { uint8_t r, g, b; float a; bool blend; };

inline Paint palette(int p, int c) {
    static const Paint t[PALETTES][ColorCount] = {
        {{215,10,110,1,false},{130,6,80,1,false},{62,6,52,1,false},{38,4,34,1,false},{105,22,88,1,false},{58,12,62,1,false},{92,8,66,1,false},
         {255,135,210,1,false},{255,30,160,.42f,true},{255,20,140,.22f,true},{255,0,120,.10f,true},{255,235,250,.95f,true},{60,235,255,1,false}},
        {{150,250,255,1,false},{40,205,250,1,false},{8,140,220,1,false},{90,225,255,1,false},{30,95,140,1,false},{14,52,92,1,false},{10,62,105,1,false},
         {190,250,255,1,false},{0,190,255,.42f,true},{0,150,255,.22f,true},{0,110,255,.10f,true},{255,255,255,.95f,true},{255,110,80,1,false}},
        {{175,215,235,1,false},{105,155,190,1,false},{62,100,135,1,false},{46,76,108,1,false},{150,200,225,1,false},{55,90,125,1,false},{120,185,215,1,false},
         {230,255,255,1,false},{90,220,255,.34f,true},{90,200,255,.18f,true},{90,180,255,.08f,true},{255,255,255,.9f,true},{210,250,255,1,false}},
        // Frozen Rock: камень, ледяные шапки, тёмный контур
        {{128,158,184,1,false},{88,116,146,1,false},{56,78,108,1,false},{28,42,68,1,false},{175,228,248,1,false},{110,170,212,1,false},{205,242,255,1,false},
         {14,24,46,1,false},{120,220,255,.34f,true},{110,205,255,.18f,true},{100,190,255,.08f,true},{255,255,255,.95f,true},{140,235,255,1,false}},
    };
    return t[p][c];
}

constexpr float CELL = 3.f;  // 10 клеток на блок
constexpr int DEPTH = 15;    // глубина объёма в единицах игры

using Cell = std::pair<int, int>;
using Cells = std::set<Cell>;

// Клетки -> прямоугольники без наложений
inline std::vector<Box> mergeCells(Cells cells) {
    std::vector<Box> out;
    while (!cells.empty()) {
        auto [x0, y0] = *cells.begin();
        int y1 = y0;
        while (cells.count({x0, y1 + 1})) y1++;
        int x1 = x0;
        for (;;) {
            bool full = true;
            for (int y = y0; y <= y1 && full; y++) full = cells.count({x1 + 1, y}) != 0;
            if (!full) break;
            x1++;
        }
        for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) cells.erase({x, y});
        out.push_back({x0 * CELL, y0 * CELL, (x1 + 1) * CELL, (y1 + 1) * CELL});
    }
    return out;
}

inline std::vector<Cells> components(Cells all) {
    std::vector<Cells> out;
    while (!all.empty()) {
        Cells part;
        std::vector<Cell> stack{*all.begin()};
        all.erase(all.begin());
        while (!stack.empty()) {
            auto [x, y] = stack.back();
            stack.pop_back();
            part.insert({x, y});
            for (Cell n : {Cell{x + 1, y}, Cell{x - 1, y}, Cell{x, y + 1}, Cell{x, y - 1}})
                if (all.erase(n)) stack.push_back(n);
        }
        out.push_back(std::move(part));
    }
    return out;
}

inline std::vector<Shape> generate(std::vector<Box> const& boxes, std::vector<Spike> const& spikes,
                                   Style style, unsigned seed, bool fill) {
    std::vector<Shape> out;
    std::mt19937 rng(seed);
    auto pick = [&](int n) { return static_cast<int>(rng() % n); };

    Cells all;
    for (auto const& b : boxes)
        for (int x = (int)std::floor(b.x1 / CELL); x <= (int)std::ceil(b.x2 / CELL); x++)
            for (int y = (int)std::floor(b.y1 / CELL); y <= (int)std::ceil(b.y2 / CELL); y++) {
                float cx = (x + .5f) * CELL, cy = (y + .5f) * CELL;
                if (cx > b.x1 && cx < b.x2 && cy > b.y1 && cy < b.y2) all.insert({x, y});
            }

    auto parts = components(all);
    int index = 0;
    for (auto const& part : parts) {
        int pal = style == Mix ? index++ % 2 : static_cast<int>(style);
        auto has = [&](int x, int y) { return part.count({x, y}) != 0; };
        auto rect = [&](float x, float y, float w, float h, int c, int z, float rot = 0.f) {
            out.push_back({x, y, w, h, rot, pal * ColorCount + c, z});
        };
        auto put = [&](Cells const& cells, int c, int z) {
            for (auto const& r : mergeCells(cells))
                rect((r.x1 + r.x2) / 2, (r.y1 + r.y2) / 2, r.x2 - r.x1, r.y2 - r.y1, c, z);
        };

        // Расстояние клетки до края фигуры (для рамки) и до верха (для градиента)
        std::map<Cell, int> inner;
        std::vector<Cell> front;
        for (auto [x, y] : part) {
            bool edge = false;
            for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) edge |= !has(x + dx, y + dy);
            if (edge) { inner[{x, y}] = 0; front.push_back({x, y}); }
        }
        for (size_t i = 0; i < front.size(); i++) {
            auto [x, y] = front[i];
            for (int dx = -1; dx <= 1; dx++) for (int dy = -1; dy <= 1; dy++) {
                Cell n{x + dx, y + dy};
                if (has(n.first, n.second) && !inner.count(n)) { inner[n] = inner[{x, y}] + 1; front.push_back(n); }
            }
        }


        auto icicles = [&](int col) { // сосульки под нижними гранями
            Cells bottom;
            for (auto [x, y] : part) if (!has(x, y - 1)) bottom.insert({x, y});
            for (auto const& r : mergeCells(bottom))
                for (float x = r.x1 + 5; x < r.x2 - 3; x += 7 + pick(6)) {
                    float len = 6 + pick(12), y = r.y1;
                    for (float w : {4.5f, 3.f, 1.4f}) { rect(x, y - len / 6, w, len / 3, col, 5); y -= len / 3; }
                }
        };

        // Frozen Rock: грани-полосы разной высоты, ледяные шапки, трещины, сосульки.
        // ~25 объектов на блок, без объёма и труб.
        if (style == Rock) {
            for (auto const& r : mergeCells(part)) {
                float w = r.x2 - r.x1, h = r.y2 - r.y1, cx = (r.x1 + r.x2) / 2, cy = (r.y1 + r.y2) / 2;
                rect(cx, cy, w + 12, h + 12, Glow1, 0);
                rect(cx, cy, w + 5, h + 5, Glow2, 0);
                rect(cx, cy, w + 3, h + 3, Line, 2);
                for (float x = r.x1; x < r.x2 - .5f;) {
                    float sw = std::min(6.f + pick(7), r.x2 - x);
                    if (r.x2 - x - sw < 4.f) sw = r.x2 - x;
                    float mx = x + sw / 2;
                    if (fill) rect(mx, cy, sw + .4f, h, Fill1 + pick(3), 3);
                    if (!has((int)std::floor(mx / CELL), (int)std::floor((r.y2 + 1) / CELL))) {
                        float ch = 4.f + pick(15);
                        rect(mx, r.y2 + (ch + 1.5f) / 2, sw + 3, ch + 3, Line, 2);
                        rect(mx, r.y2 + ch / 2, sw, ch + .4f, Fill1, 3);
                        rect(mx, r.y2 + ch + 1.5f, sw, 3.f, TopFace, 4);
                        if (pick(3) == 0) rect(mx, r.y2 + ch + 4.f, sw * .5f, 2.5f, Shine, 5);
                    }
                    x += sw;
                }
                if (w >= 8 && h >= 8)
                    for (int i = 0, n = std::max(1, (int)(w * h / 900)); i < n; i++) {
                        float px = r.x1 + 4 + pick((int)w - 7), py = r.y1 + 4 + pick((int)h - 7);
                        rect(px, py, 1.4f, 8.f + pick(10), Shine, 6, 35.f);          // блик на грани
                        float ang = (float)pick(360), a = ang * 3.14159265f / 180, len = 6.f + pick(5);
                        for (int k = 0; k < 2; k++) {                                // трещина из 2 звеньев
                            float nx = px + std::cos(a) * len, ny = py + std::sin(a) * len;
                            if (nx < r.x1 + 1 || nx > r.x2 - 1 || ny < r.y1 + 1 || ny > r.y2 - 1) break;
                            rect(px + std::cos(a) * len / 2, py + std::sin(a) * len / 2, len, .9f, Pattern, 4, -ang);
                            px += std::cos(a) * len; py += std::sin(a) * len; ang += pick(80) - 40; a = ang * 3.14159265f / 180;
                        }
                    }
            }
            icicles(Bevel);
            continue;
        }

        // Передняя грань: каждая клетка красится ровно один раз
        std::map<int, Cells> layers;
        for (auto [x, y] : part) {
            int d = inner[{x, y}], c;
            if (d == 0 || d == 3) c = Line;
            else if (d < 3) c = Bevel;
            else if (!fill) continue;
            else {
                int up = 1;
                while (up < 16 && has(x, y + up)) up++;
                c = up < 8 ? Fill1 : up < 15 ? Fill2 : Fill3;
                int u = ((x % 9) + 9) % 9, v = ((y % 9) + 9) % 9;
                int bx = (x - u) / 9, by = (y - v) / 9;
                unsigned h = (unsigned)(bx * 73856093) ^ (unsigned)(by * 19349663) ^ seed * 83492791u;
                if (pal == 0 && up >= 8 && u >= 1 && u <= 6 && v >= 1 && v <= 6 && h % 4 != 0 && d > 4)
                    c = (h % 3 == 0 && u >= 3 && u <= 4 && v >= 3 && v <= 4) ? Fill2 : Pattern; // квадратный узор
                if (pal == 1 && d > 4 && (((x + y) % 19) + 19) % 19 < (up < 12 ? 4 : 2)) c = Pattern; // стеклянный блик
                if (d == 4) c = pal == 0 ? Fill1 : Fill2;
            }
            layers[c].insert({x, y});
        }
        for (auto const& [c, cells] : layers) put(cells, c, 3);

        // Glow: три кольца снаружи, без наложений, поэтому без ярких пятен в углах
        std::map<int, Cells> rings;
        for (auto const& [cell, d] : inner) {
            if (d != 0) continue;
            for (int dx = -4; dx <= 4; dx++) for (int dy = -4; dy <= 4; dy++) {
                Cell n{cell.first + dx, cell.second + dy};
                if (all.count(n)) continue;
                float dist = std::sqrt(float(dx * dx + dy * dy));
                if (dist > 4.3f) continue;
                int r = dist <= 1.5f ? 0 : dist <= 2.9f ? 1 : 2;
                rings[r].insert(n);
            }
        }
        rings[1] = [&] { Cells c; for (auto& n : rings[1]) if (!rings[0].count(n)) c.insert(n); return c; }();
        rings[2] = [&] { Cells c; for (auto& n : rings[2]) if (!rings[0].count(n) && !rings[1].count(n)) c.insert(n); return c; }();
        for (auto const& [r, cells] : rings) put(cells, Glow1 + r, 0);

        // Объём: закрашенные верхняя и правая грани + задние рёбра
        Cells top, right;
        for (auto [x, y] : part) {
            if (!has(x, y + 1)) top.insert({x, y});
            if (!has(x + 1, y)) right.insert({x, y});
        }
        auto topRuns = mergeCells(top), rightRuns = mergeCells(right);
        for (int k = 2; k < DEPTH; k += 3) { // шаг 3: в 3 раза меньше объектов
            for (auto const& r : topRuns)
                rect((r.x1 + r.x2) / 2 + k, r.y2 + k, r.x2 - r.x1, 3.4f, TopFace, -3);
            for (auto const& r : rightRuns)
                rect(r.x2 + k, (r.y1 + r.y2) / 2 + k, 3.4f, r.y2 - r.y1, SideFace, -4);
        }
        for (auto const& r : topRuns)
            rect((r.x1 + r.x2) / 2 + DEPTH, r.y2 + DEPTH, r.x2 - r.x1, 1.3f, Line, -2);
        for (auto const& r : rightRuns)
            rect(r.x2 + DEPTH, (r.y1 + r.y2) / 2 + DEPTH, 1.3f, r.y2 - r.y1, Line, -2);
        for (auto const& r : topRuns)
            for (float x : {r.x1, r.x2})
                rect(x + DEPTH / 2.f, r.y2 + DEPTH / 2.f, DEPTH * 1.414f, 1.2f, Line, -1, -45.f);
        for (auto const& r : rightRuns)
            for (float y : {r.y1, r.y2})
                rect(r.x2 + DEPTH / 2.f, y + DEPTH / 2.f, DEPTH * 1.414f, 1.2f, Line, -1, -45.f);

        // Арт-детали
        auto sparkle = [&](float x, float y, float s) {
            rect(x, y, s, .7f, Shine, 5);
            rect(x, y, .7f, s, Shine, 5);
            rect(x, y, s / 3.5f, s / 3.5f, Shine, 5, 45.f);
        };
        for (auto const& r : topRuns) {
            float len = r.x2 - r.x1;
            if (len < 24) continue;
            sparkle(r.x1 + 14 + pick(5), r.y2 - 16, 9);
            if (len >= 55) sparkle(r.x1 + len * .55f + pick(8), r.y2 - 20 - pick(5), 6);
            if (style != Ice && len >= 55) { // светящийся купол на верхней грани
                float cx = (r.x1 + r.x2) / 2 + 7, base = r.y2 + 6;
                for (int i = 0; i < 6; i++) {
                    float w = 22 * std::sqrt(1 - (i / 6.f) * (i / 6.f));
                    rect(cx, base + i * 1.3f, w + 3, 1.4f, Line, -1);
                    if (i < 5) rect(cx, base + i * 1.3f, w, 1.4f, Accent, 0);
                }
                if (pick(2) == 0) { // дуга-цепь над куполом
                    for (int i = -6; i <= 6; i++)
                        rect(cx + i * 4.f, base + 11 + i * i * .28f, 4.2f, i % 2 ? 5.f : 3.f, i % 2 ? Line : Bevel, 4, -i * 7.f);
                    for (float e : {-27.f, 27.f}) rect(cx + e, base + 22, 5, 5, Shine, 5, 45.f);
                }
            }
        }

        // Фоновая 3D-труба под фигурой
        auto low = *std::min_element(part.begin(), part.end(), [](Cell a, Cell b) {
            return a.second != b.second ? a.second < b.second : a.first < b.first; });
        if (style != Ice) {
            float x = low.first * CELL + 9, y = low.second * CELL;
            float side = index % 2 ? -1.f : 1.f;
            auto pipe = [&](float px, float elbow, float end) { // вниз, вбок, вниз
                float bottom = y - 52;
                rect(px, (y + elbow) / 2, 1.3f, y - elbow, TopFace, -6);
                rect((px + end) / 2, elbow, std::abs(end - px) + 1.3f, 1.3f, TopFace, -6);
                rect(end, (elbow + bottom) / 2, 1.3f, elbow - bottom, TopFace, -6);
            };
            pipe(x, y - 24, x + side * 34);
            pipe(x + 9, y - 24 + side * 9, x + 9 + side * 34);
        } else {
            icicles(Line);
            // Трещины внутри
            std::vector<Cell> deep;
            for (auto const& [cell, d] : inner) if (d > 6) deep.push_back(cell);
            for (size_t i = 0; i < deep.size() / 60 + 1 && !deep.empty(); i++) {
                auto [cx, cy] = deep[pick((int)deep.size())];
                float x = (cx + .5f) * CELL, y = (cy + .5f) * CELL, ang = (float)pick(360);
                for (int k = 0; k < 4; k++) {
                    float len = 5.f + pick(6), a = ang * 3.14159265f / 180;
                    float nx = x + std::cos(a) * len, ny = y + std::sin(a) * len;
                    if (!has((int)std::floor(nx / CELL), (int)std::floor(ny / CELL))) break;
                    rect((x + nx) / 2, (y + ny) / 2, len, .8f, Line, 4, -ang); // в GD поворот по часовой
                    x = nx; y = ny; ang += pick(100) - 50;
                }
            }
        }
    }

    // Неоновые шипы поверх выделенных
    for (auto const& s : spikes) {
        int pal = style == Mix ? 0 : static_cast<int>(style);
        auto tri = [&](float base, float halfW, float height, int c, int z) {
            for (int i = 0; i < 14; i++) {
                float t = (i + .5f) / 14.f, local = base + t * height, w = 2 * halfW * (1 - t) + .6f;
                float h = height / 14.f + .15f;
                float dx = 0, dy = local;
                if (s.dir == 1) { dx = local; dy = 0; }
                if (s.dir == 2) { dy = -local; }
                if (s.dir == 3) { dx = -local; dy = 0; }
                bool side = s.dir % 2 == 1;
                out.push_back({s.x + dx, s.y + dy, side ? h : w, side ? w : h, 0, pal * ColorCount + c, z});
            }
        };
        tri(-17, 17, 34, Glow2, 4);
        tri(-15, 14, 28, Line, 5);
        tri(-12, 9.5f, 19, Bevel, 6);
        tri(-10, 5, 10, Fill1, 7);
    }
    return out;
}

} // namespace decor
