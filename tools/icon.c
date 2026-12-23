// Turns a square PNG into a Windows icon: icon <in.png> <out.ico>
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <stdlib.h>

#define SIZES 5

// Every new pixel is the average of the old ones it covers, weighed by how solid they are
static unsigned char* shrink(const unsigned char* from, int w, int h, int size) {
    unsigned char* to = malloc((size_t)size * (size_t)size * 4);
    if (!to) return NULL;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            int x0 = x * w / size, x1 = (x + 1) * w / size, y0 = y * h / size, y1 = (y + 1) * h / size;
            if (x1 <= x0) x1 = x0 + 1;
            if (y1 <= y0) y1 = y0 + 1;
            double sum[3] = {0}, alpha = 0;
            for (int v = y0; v < y1; v++)
                for (int u = x0; u < x1; u++) {
                    const unsigned char* p = from + ((size_t)v * (size_t)w + (size_t)u) * 4;
                    for (int c = 0; c < 3; c++) sum[c] += p[c] * p[3];
                    alpha += p[3];
                }
            unsigned char* out = to + (y * size + x) * 4;
            for (int c = 0; c < 3; c++) out[c] = alpha > 0 ? (unsigned char)(sum[c] / alpha + 0.5) : 0;
            out[3] = (unsigned char)(alpha / ((x1 - x0) * (y1 - y0)) + 0.5);
        }
    return to;
}

static void put(FILE* f, unsigned value, int bytes) {
    for (int i = 0; i < bytes; i++) fputc((int)(value >> (8 * i) & 255), f);
}

int main(int argc, char** argv) {
    if (argc != 3) { fprintf(stderr, "Usage: icon <in.png> <out.ico>\n"); return 1; }
    int w, h, channels;
    unsigned char* picture = stbi_load(argv[1], &w, &h, &channels, 4);
    if (!picture) { fprintf(stderr, "%s could not be read as a PNG\n", argv[1]); return 1; }

    static const int sizes[SIZES] = {16, 32, 48, 64, 256};
    unsigned char* png[SIZES];
    int length[SIZES];
    for (int i = 0; i < SIZES; i++) {
        unsigned char* small = shrink(picture, w, h, sizes[i]);
        png[i] = small ? stbi_write_png_to_mem(small, sizes[i] * 4, sizes[i], sizes[i], 4, &length[i]) : NULL;
        if (!png[i]) return 1;
        free(small);
    }
    FILE* f = fopen(argv[2], "wb");
    if (!f) { fprintf(stderr, "%s could not be written\n", argv[2]); return 1; }
    put(f, 0, 2); put(f, 1, 2); put(f, SIZES, 2);
    unsigned at = 6 + 16 * SIZES;
    for (int i = 0; i < SIZES; i++) {
        put(f, (unsigned)sizes[i] & 255, 1); put(f, (unsigned)sizes[i] & 255, 1);   // 0 means 256
        put(f, 0, 2); put(f, 1, 2); put(f, 32, 2);
        put(f, (unsigned)length[i], 4); put(f, at, 4);
        at += (unsigned)length[i];
    }
    for (int i = 0; i < SIZES; i++) { fwrite(png[i], 1, (size_t)length[i], f); free(png[i]); }
    stbi_image_free(picture);
    return fclose(f) == 0 ? 0 : 1;
}
