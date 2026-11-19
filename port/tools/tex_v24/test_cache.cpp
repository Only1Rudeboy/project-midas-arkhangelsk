/* tex_v24 part B: the renderer's range delete (gfx_texture_cache_delete_ranges_now),
 * extracted verbatim from port/fast3d/gfx_pc.cpp by test.sh into cache_fn.inl and
 * run against the real TextureCacheKey/Map/Value (gfx_pc.h) with a model of the
 * rest of the cache. Checks it against a brute-force answer and counts the
 * re-imports a menu context swap costs with the old whole-cache clear vs now. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <list>
#include <set>
#include <algorithm>
#include "gfx_pc.h"

typedef std::vector<uint32_t> GeFreeTextureIds;
static struct {
    TextureCacheMap map;
    std::list<TextureCacheMapIter> lru;
    GeFreeTextureIds free_texture_ids;
} gfx_texture_cache;
static struct { TextureCacheNode* textures[2]; } rendering_state;
static struct { bool textures_changed[2]; } rdp;
static uint32_t ge_state_serial, ge_texcache_gen, ge_texcache_delete_gen;
static int flushes;
static void gfx_flush(void) { flushes++; }

#include "cache_fn.inl"

static int fails;
#define CHECK(c, ...) do { if (c) { printf("PASS "); printf(__VA_ARGS__); printf("\n"); } else { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t rng = 12345;
static uint32_t rnd(void) { rng = rng * 1103515245u + 12345u; return rng >> 8; }
static uint32_t nextid = 1;

static void add(const uint8_t* a, const uint8_t* pal, uint32_t line, uint8_t masks) {
    TextureCacheKey k;
    memset(&k, 0, sizeof(k));
    k.texture_addr = a;
    k.palette_addrs[0] = pal;
    k.line_size_bytes = line;
    k.size_bytes = line * 8;
    k.masks = masks;
    auto r = gfx_texture_cache.map.insert(std::make_pair(k, TextureCacheValue()));
    if (!r.second) return;
    r.first->second.texture_id = nextid++;
    r.first->second.lru_location = gfx_texture_cache.lru.insert(gfx_texture_cache.lru.end(), { r.first });
}
static void reset(void) {
    gfx_texture_cache.map.clear();
    gfx_texture_cache.lru.clear();
    gfx_texture_cache.free_texture_ids.clear();
    rendering_state.textures[0] = rendering_state.textures[1] = nullptr;
    rdp.textures_changed[0] = rdp.textures_changed[1] = false;
}

int main(void) {
    static uint8_t pool[1 << 20];   /* the model texture pool */
    typedef std::pair<const uint8_t*, const uint8_t*> R;

    /* 1. random cache vs brute force, 200 rounds of random overlapping ranges */
    int bad = 0, rounds = 200, totaldel = 0, totalkept = 0;
    for (int round = 0; round < rounds; round++) {
        reset();
        for (int i = 0; i < 400; i++) {
            const uint8_t* a = pool + (rnd() % (sizeof(pool) / 8)) * 8;
            const uint8_t* pal = (rnd() % 4 == 0) ? pool + (rnd() % (sizeof(pool) / 8)) * 8 : nullptr;
            const int keys = 1 + rnd() % 3;    /* the same bytes under other masks/lines */
            for (int j = 0; j < keys; j++) add(a, pal, 8u << (rnd() % 4), (uint8_t)(rnd() % 6));
        }
        std::vector<R> ranges;
        const int nr = 1 + rnd() % 12;
        for (int i = 0; i < nr; i++) {
            const uint8_t* s = pool + rnd() % (sizeof(pool) - 70000);
            ranges.push_back(R(s, s + 1 + rnd() % 65536));
        }
        if (nr > 2) ranges.push_back(R(ranges[0].first + 1, ranges[0].second - 1 > ranges[0].first + 1 ? ranges[0].second - 1 : ranges[0].first + 2)); /* nested */
        if (nr > 3) ranges.push_back(R(ranges[1].second, ranges[1].second + 64)); /* touching */
        auto in = [&ranges](const uint8_t* a) {
            if (a == nullptr) return false;
            for (const R& r : ranges) if (a >= r.first && a < r.second) return true;
            return false;
        };
        std::set<uint32_t> expect_keep, expect_del;
        for (auto& e : gfx_texture_cache.map) {
            const bool h = in(e.first.texture_addr) || in(e.first.palette_addrs[0]) || in(e.first.palette_addrs[1]);
            (h ? expect_del : expect_keep).insert(e.second.texture_id);
        }
        /* bind one hit and one miss node */
        TextureCacheNode *hitn = nullptr, *keepn = nullptr;
        for (auto& e : gfx_texture_cache.map) {
            if (expect_del.count(e.second.texture_id) && hitn == nullptr) hitn = &e;
            if (expect_keep.count(e.second.texture_id) && keepn == nullptr) keepn = &e;
        }
        rendering_state.textures[0] = hitn;
        rendering_state.textures[1] = keepn;
        const uint32_t g0 = ge_texcache_gen, d0 = ge_texcache_delete_gen;
        std::vector<R> copy = ranges;
        gfx_texture_cache_delete_ranges_now(copy);
        std::set<uint32_t> got_keep;
        for (auto& e : gfx_texture_cache.map) got_keep.insert(e.second.texture_id);
        std::set<uint32_t> got_free(gfx_texture_cache.free_texture_ids.begin(), gfx_texture_cache.free_texture_ids.end());
        bool ok = got_keep == expect_keep && got_free == expect_del && gfx_texture_cache.lru.size() == gfx_texture_cache.map.size();
        for (auto& l : gfx_texture_cache.lru) ok = ok && gfx_texture_cache.map.count(l.it->first) == 1;
        if (hitn) ok = ok && rendering_state.textures[0] == nullptr && rdp.textures_changed[0];
        ok = ok && rendering_state.textures[1] == keepn && !rdp.textures_changed[1];
        ok = ok && (expect_del.empty() ? (ge_texcache_gen == g0 && ge_texcache_delete_gen == d0)
                                       : (ge_texcache_gen == g0 + 1 && ge_texcache_delete_gen == d0 + 1));
        if (!ok) bad++;
        totaldel += (int)expect_del.size();
        totalkept += (int)expect_keep.size();
    }
    CHECK(bad == 0, "range delete = brute force in %d random rounds (%d nodes dropped, %d kept; nested/touching/overlapping ranges, palettes, bound textures, LRU, generations)", rounds, totaldel, totalkept);

    /* 2. edge: range end is exclusive, start inclusive, empty map, no hit = no flush */
    reset();
    add(pool + 100, nullptr, 64, 0);
    add(pool + 200, nullptr, 64, 0);
    {
        std::vector<R> r(1, R(pool + 101, pool + 200));
        flushes = 0;
        gfx_texture_cache_delete_ranges_now(r);
        CHECK(gfx_texture_cache.map.size() == 2 && flushes == 0, "addresses just outside [start,end) stay, no flush when nothing matches");
        r.assign(1, R(pool + 100, pool + 101));
        gfx_texture_cache_delete_ranges_now(r);
        CHECK(gfx_texture_cache.map.size() == 1 && gfx_texture_cache.map.begin()->first.texture_addr == pool + 200 && flushes == 1,
              "start inclusive, one flush before the first erase");
        reset();
        r.assign(1, R(pool, pool + 10));
        gfx_texture_cache_delete_ranges_now(r);
        CHECK(gfx_texture_cache.map.empty(), "empty cache: nothing to do");
    }

    /* 3. the menu swap: a scene of 56 cached textures (Rudi's log: "uploads 56
     * (69.2 ms)" after a context swap), of which K look different in Options */
    {
        const int scene = 56;
        for (int K = 0; K <= 8; K += 4) {
            reset();
            for (int i = 0; i < scene; i++) add(pool + i * 4096, nullptr, 64, 0);
            std::vector<R> r;
            for (int i = 0; i < K; i++) r.push_back(R(pool + i * 4096 * 3, pool + i * 4096 * 3 + 2048));
            if (!r.empty()) gfx_texture_cache_delete_ranges_now(r);
            const int reimport_new = scene - (int)gfx_texture_cache.map.size();
            CHECK(reimport_new == K, "menu swap, %d of %d textures differ in Options: re-imports old (whole clear) %d -> v24 %d", K, scene, scene, reimport_new);
        }
    }
    printf("%s\n", fails ? "SOME tex_v24 cache checks FAILED" : "ALL tex_v24 cache checks PASS");
    return fails != 0;
}
