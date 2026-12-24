/* ttf_check FONT... : src/lib/ttf.inc against FreeType, every glyph of the fonts at some sizes. MODE = 0 normal, 1 light, 2 mono, 3 no hinting. Not part of the build:
 *   gcc -O2 -I/usr/include/freetype2 tools/ttf_check.c -lfreetype -lm -o build/ttf_check */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include "../src/lib/ttf.inc"
int main(int argc, char **argv) {
    FT_Library lib;
    FT_Init_FreeType(&lib);
    const int mode = getenv("MODE") ? atoi(getenv("MODE")) : getenv("NOHINT") ? TTF_NONE : TTF_NORMAL, show = getenv("SHOW") ? atoi(getenv("SHOW")) : 0;
    const FT_Int32 load = FT_LOAD_DEFAULT | (mode == TTF_NONE ? FT_LOAD_NO_HINTING : mode == TTF_MONO ? FT_LOAD_TARGET_MONO : mode == TTF_LIGHT ? FT_LOAD_TARGET_LIGHT : FT_LOAD_TARGET_NORMAL);
    long total = 0, shape = 0, metric = 0, far = 0, near = 0, kerns = 0;
    for (int a = 1; a < argc; a++) {
        FILE *fp = fopen(argv[a], "rb");
        if (!fp) continue;
        fseek(fp, 0, SEEK_END); const size_t n = (size_t)ftell(fp); rewind(fp);
        uint8_t *d = malloc(n); if (fread(d, 1, n, fp) != n) return 1; fclose(fp);
        Font f; const char *e = font_open(&f, d, n, 0);
        FT_Face face;
        if (e || FT_New_Memory_Face(lib, d, (FT_Long)n, 0, &face)) { printf("%s: %s\n", argv[a], e ? e : "FreeType refuses it"); free(d); continue; }
        static const int sizes[] = {9, 12, 13, 18, 24, 40};
        long t0 = total, s0 = shape, m0 = metric, f0 = far, n0 = near, k0 = kerns;
        for (int z = 0; z < 6; z++) {
            FT_Set_Pixel_Sizes(face, 0, (FT_UInt)sizes[z]);
            Sized s; sized_open(&s, &f, sizes[z], mode);
            const FT_Size_Metrics *sm = &face->size->metrics;
            if (sm->ascender != ((px26(&f, &s, f.asc) + 63) & -64) || sm->descender != (px26(&f, &s, f.desc) & -64) || sm->height != ((px26(&f, &s, f.asc - f.desc + f.gap) + 32) & -64)) printf("%s %d: metrics %ld %ld %ld\n", argv[a], sizes[z], sm->ascender, sm->descender, sm->height);
            const int step = f.nglyphs > 1500 ? f.nglyphs / 1500 + 1 : 1;
            for (int g = 0; g < f.nglyphs; g += step) {
                Glyph o;
                const int bad = font_glyph(&s, g, &o), fb = FT_Load_Glyph(face, (FT_UInt)g, load) || FT_Render_Glyph(face->glyph, mode == TTF_MONO ? FT_RENDER_MODE_MONO : FT_RENDER_MODE_NORMAL);
                total++;
                const FT_GlyphSlot q = face->glyph;
                if (bad || fb) { if (!bad != !fb) shape++; free(o.px); continue; }
                if ((int)(q->advance.x >> 6) != o.adv) { metric++; if (show > 1) printf("  adv %s %d g%d: %ld/64 ours %d\n", argv[a], sizes[z], g, q->advance.x, o.adv); }
                if ((int)q->bitmap.width != o.w || (int)q->bitmap.rows != o.h || (o.w && (q->bitmap_left != o.left || q->bitmap_top != o.top))) { shape++; if (show) printf("  shape %s %d g%d: %dx%d %d,%d ours %dx%d %d,%d\n", argv[a], sizes[z], g, q->bitmap.width, q->bitmap.rows, q->bitmap_left, q->bitmap_top, o.w, o.h, o.left, o.top); free(o.px); continue; }
                int mx = 0;
                for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) { const uint8_t *row = q->bitmap.buffer + y * q->bitmap.pitch; const int v = abs(o.px[y * o.w + x] - (mode == TTF_MONO ? (row[x / 8] >> (7 - x % 8) & 1) * 255 : row[x])); if (v > mx) mx = v; }
                if (mx > 4) { far++; if (show) printf("  pixels %s %d g%d: off by %d\n", argv[a], sizes[z], g, mx); } else if (mx) near++;
                free(o.px);
            }
            for (int i = 'A'; i < 'z'; i++) for (int j = 'A'; j < 'z'; j++) {
                FT_Vector k; const FT_UInt u = FT_Get_Char_Index(face, (FT_ULong)i), v = FT_Get_Char_Index(face, (FT_ULong)j);
                if ((int)u != font_index(&f, (uint32_t)i)) metric++;
                FT_Get_Kerning(face, u, v, FT_KERNING_DEFAULT, &k);
                if (k.x / 64 != kern_px(&f, &s, (int)u, (int)v)) kerns++;
            }
            sized_free(&s);
        }
        const char *b = strrchr(argv[a], '/');
        printf("%-44s glyphs %6ld  box %5ld  advance %5ld  pixels>4 %5ld  pixels<=4 %5ld  kerning %ld\n", b ? b + 1 : argv[a], total - t0, shape - s0, metric - m0, far - f0, near - n0, kerns - k0);
        FT_Done_Face(face); free(d);
    }
    printf("all: glyphs %ld box %ld advance %ld pixels>4 %ld pixels<=4 %ld kerning %ld\n", total, shape, metric, far, near, kerns);
    return 0;
}
