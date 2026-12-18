// Host tests for the pure touch helpers (no Geode needed): make -C tests
#include <gui/Touch.hpp>
#include <cstdio>
#include <cstdlib>

using namespace cmm::touch;
static int failed = 0, passed = 0;
#define CHECK(c) do { if (c) passed++; else { failed++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
static bool eq(Vec a, Vec b) { return a.x == b.x && a.y == b.y; }

int main() {
    // The menu button stays fully on screen.
    CHECK(eq(clampButton({-5, 10}, {800, 480}, 20), {20, 20}));
    CHECK(eq(clampButton({900, 500}, {800, 480}, 20), {780, 460}));
    CHECK(eq(clampButton({400, 240}, {800, 480}, 20), {400, 240}));
    // Boxes include their edges.
    CHECK(insideBox({10, 10}, {10, 10, 5, 5}));
    CHECK(insideBox({15, 15}, {10, 10, 5, 5}));
    CHECK(!insideBox({15.1f, 12}, {10, 10, 5, 5}));
    // Circles include their edge.
    CHECK(insideCircle({3, 4}, {0, 0}, 5));
    CHECK(!insideCircle({4, 4}, {0, 0}, 5));
    // A tap moves at most the slop; more is a drag.
    CHECK(isTap({0, 0}, {6, 8}, 10));
    CHECK(!isTap({0, 0}, {9, 9}, 10));
    std::printf("%d/%d checks passed\n", passed, passed + failed);
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
