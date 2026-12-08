// Emberdeep - SRAM save games and the hall of heroes.

#include "emb.h"
#include "bn_sram.h"
#include "bn_span.h"
#include "bn_memory.h"

namespace emb::save
{

namespace
{

constexpr int SRAM_SIZE = 32 * 1024;
constexpr int RANK_OFFSET = SRAM_SIZE - 256;
constexpr int GAME_LIMIT = RANK_OFFSET;
constexpr uint32_t GAME_MAGIC = 0x454D4233;   // "EMB3"
constexpr uint32_t RANK_MAGIC = 0x454D5231;

BN_DATA_EWRAM_BSS uint8_t buffer[GAME_LIMIT];
int pos;
bool overflow;

void put(uint8_t v)
{
    if(pos < GAME_LIMIT)
    {
        buffer[pos++] = v;
    }
    else
    {
        overflow = true;
    }
}

void put_bytes(const void* data, int size)
{
    const uint8_t* p = static_cast<const uint8_t*>(data);

    for(int i = 0; i < size; ++i)
    {
        put(p[i]);
    }
}

void put_u16(int v)
{
    put(uint8_t(v & 0xFF));
    put(uint8_t((v >> 8) & 0xFF));
}

void put_u32(uint32_t v)
{
    put_u16(int(v & 0xFFFF));
    put_u16(int(v >> 16));
}

void put_rle(const uint8_t* data, int size)
{
    int i = 0;

    while(i < size)
    {
        uint8_t v = data[i];
        int run = 1;

        while(i + run < size && data[i + run] == v && run < 255)
        {
            ++run;
        }

        put(uint8_t(run));
        put(v);
        i += run;
    }
}

uint8_t get()
{
    if(pos < GAME_LIMIT)
    {
        return buffer[pos++];
    }

    overflow = true;
    return 0;
}

void get_bytes(void* data, int size)
{
    uint8_t* p = static_cast<uint8_t*>(data);

    for(int i = 0; i < size; ++i)
    {
        p[i] = get();
    }
}

int get_u16()
{
    int lo = get();
    return lo | (get() << 8);
}

uint32_t get_u32()
{
    uint32_t lo = uint32_t(get_u16());
    return lo | (uint32_t(get_u16()) << 16);
}

void get_rle(uint8_t* data, int size)
{
    int i = 0;

    while(i < size && ! overflow)
    {
        int run = get();
        uint8_t v = get();

        if(run == 0)
        {
            overflow = true;
            return;
        }

        for(int k = 0; k < run && i < size; ++k)
        {
            data[i++] = v;
        }
    }
}

uint32_t checksum(int size)
{
    uint32_t h = 2166136261u;

    for(int i = 0; i < size; ++i)
    {
        h = (h ^ buffer[i]) * 16777619u;
    }

    return h;
}

struct RankBlock
{
    uint32_t magic;
    Rank ranks[RANKS];
};

void write_game(bool keep_far_monsters)
{
    pos = 0;
    overflow = false;
    put_u32(GAME_MAGIC);
    put_u32(0);  // size, patched below
    put_u32(0);  // checksum, patched below
    put_bytes(&g, sizeof(Game));

    for(int d = 1; d <= MAX_DEPTH; ++d)
    {
        const Level& L = levels[d];
        put(L.generated);

        if(! L.generated)
        {
            continue;
        }

        put_rle(L.terrain, N);
        put_rle(L.trap, N);
        put_rle(L.seen, N / 8);
        put_u16(L.entrance);
        put_u16(L.exit);
        put(L.boss_alive);
        put_u16(L.spawn_timer);

        int count = 0;
        bool keep = keep_far_monsters || d == g.depth || L.boss_alive;

        for(const Monster& m : L.mons)
        {
            count += m.alive() && keep;
        }

        put(uint8_t(count));

        for(const Monster& m : L.mons)
        {
            if(m.alive() && keep)
            {
                put_bytes(&m, sizeof(Monster));
            }
        }

        count = 0;

        for(const GroundItem& gi : L.items)
        {
            count += gi.item.kind != IK_NONE;
        }

        put(uint8_t(count));

        for(const GroundItem& gi : L.items)
        {
            if(gi.item.kind != IK_NONE)
            {
                put_bytes(&gi, sizeof(GroundItem));
            }
        }
    }
}

}

void init()
{
}

bool exists()
{
    uint32_t magic = 0;
    bn::sram::read(magic);
    return magic == GAME_MAGIC;
}

bool save_game()
{
    write_game(true);

    if(overflow)
    {
        // Too big: forget the monsters of levels the hero is not on.
        write_game(false);
    }

    if(overflow)
    {
        return false;
    }

    int size = pos;
    buffer[4] = uint8_t(size & 0xFF);
    buffer[5] = uint8_t((size >> 8) & 0xFF);
    buffer[6] = 0;
    buffer[7] = 0;
    buffer[8] = buffer[9] = buffer[10] = buffer[11] = 0;
    uint32_t sum = checksum(size);
    buffer[8] = uint8_t(sum & 0xFF);
    buffer[9] = uint8_t((sum >> 8) & 0xFF);
    buffer[10] = uint8_t((sum >> 16) & 0xFF);
    buffer[11] = uint8_t(sum >> 24);

    bn::span<const uint8_t> span(buffer, size);
    bn::sram::write_span_offset(span, 0);
    return true;
}

bool load_game()
{
    if(! exists())
    {
        return false;
    }

    bn::span<uint8_t> span(buffer, GAME_LIMIT);
    bn::sram::read_span_offset(span, 0);
    pos = 0;
    overflow = false;

    if(get_u32() != GAME_MAGIC)
    {
        return false;
    }

    int size = int(get_u32());
    uint32_t stored = get_u32();

    if(size <= 12 || size > GAME_LIMIT)
    {
        return false;
    }

    buffer[8] = buffer[9] = buffer[10] = buffer[11] = 0;

    if(checksum(size) != stored)
    {
        return false;
    }

    get_bytes(&g, sizeof(Game));

    for(int d = 1; d <= MAX_DEPTH; ++d)
    {
        Level& L = levels[d];
        L.generated = get();

        for(Monster& m : L.mons)
        {
            m = Monster();
        }

        for(GroundItem& gi : L.items)
        {
            gi = GroundItem();
        }

        if(! L.generated)
        {
            continue;
        }

        get_rle(L.terrain, N);
        get_rle(L.trap, N);
        get_rle(L.seen, N / 8);
        L.entrance = uint16_t(get_u16());
        L.exit = uint16_t(get_u16());
        L.boss_alive = get();
        L.spawn_timer = uint16_t(get_u16());

        int count = get();

        for(int i = 0; i < count && i < MAX_MONS; ++i)
        {
            get_bytes(&L.mons[i], sizeof(Monster));
        }

        count = get();

        for(int i = 0; i < count && i < MAX_GROUND; ++i)
        {
            get_bytes(&L.items[i], sizeof(GroundItem));
        }
    }

    return ! overflow;
}

void erase()
{
    uint32_t zero = 0;
    bn::sram::write(zero);
}

int ranks(Rank* out)
{
    RankBlock block;
    bn::sram::read_offset(block, RANK_OFFSET);

    if(block.magic != RANK_MAGIC)
    {
        return 0;
    }

    int n = 0;

    for(const Rank& r : block.ranks)
    {
        if(r.score && n < RANKS)
        {
            out[n++] = r;
        }
    }

    return n;
}

void add_rank(const Rank& r)
{
    RankBlock block;
    bn::sram::read_offset(block, RANK_OFFSET);

    if(block.magic != RANK_MAGIC)
    {
        bn::memory::clear(sizeof(RankBlock), *reinterpret_cast<uint8_t*>(&block));
        block.magic = RANK_MAGIC;
    }

    // insert sorted by score
    Rank list[RANKS + 1];
    int n = 0;

    for(const Rank& e : block.ranks)
    {
        if(e.score)
        {
            list[n++] = e;
        }
    }

    list[n++] = r;

    for(int i = 1; i < n; ++i)
    {
        for(int j = i; j > 0 && list[j].score > list[j - 1].score; --j)
        {
            Rank t = list[j]; list[j] = list[j - 1]; list[j - 1] = t;
        }
    }

    bn::memory::clear(sizeof(block.ranks), *reinterpret_cast<uint8_t*>(block.ranks));

    for(int i = 0; i < n && i < RANKS; ++i)
    {
        block.ranks[i] = list[i];
    }

    bn::sram::write_offset(block, RANK_OFFSET);
}

}
