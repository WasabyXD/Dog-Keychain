from PIL import Image
import numpy as np

# --- CONFIGURAÇÕES ---
INPUT_FILE = "spritesheet_dogs.png"
OUTPUT_HEADER = "dog_sprites.h"
ROWS = 11
COLS = 4

# Tamanho final de cada quadro na tela 240x240
# 200x112 cabe perfeitamente dentro do círculo sem cortar a linha 11 (2 gatos)
TARGET_W = 200
TARGET_H = 112

# Cor transparente (Magenta puro RGB565 = 0xF81F)
CHROMA_KEY_RGB = (255, 0, 255)
CHROMA_KEY_565 = 0xF81F

def rgb888_to_rgb565(r, g, b):
    val = ((int(r) & 0xF8) << 8) | ((int(g) & 0xFC) << 3) | (int(b) >> 3)
    # Evita colisão caso algum pixel real do gato tenha exatamente 0xF81F
    return 0xF81E if val == CHROMA_KEY_565 else val

img = Image.open(INPUT_FILE).convert("RGBA")
img_w, img_h = img.size

cell_w = img_w / COLS
cell_h = img_h / ROWS

frames_c_arrays = []
table_entries = []

for r in range(ROWS):
    row_names = []
    for c in range(COLS):
        left = round(c * cell_w)
        upper = round(r * cell_h)
        right = round((c + 1) * cell_w)
        lower = round((r + 1) * cell_h)

        cell = img.crop((left, upper, right, lower))

        # Redimensiona mantendo aspecto e preservando bordas nítidas de pixel art
        scale = min(TARGET_W / cell.width, TARGET_H / cell.height)
        new_w = max(1, round(cell.width * scale))
        new_h = max(1, round(cell.height * scale))
        resized = cell.resize((new_w, new_h), Image.Resampling.NEAREST)

        # Centraliza no quadro final com fundo chroma key (transparente no TFT)
        canvas = Image.new("RGBA", (TARGET_W, TARGET_H), (*CHROMA_KEY_RGB, 255))
        offset_x = (TARGET_W - new_w) // 2
        offset_y = (TARGET_H - new_h) // 2

        # Binariza o canal alfa para evitar contorno serrilhado
        arr = np.array(resized)
        alpha = arr[:, :, 3]
        mask = Image.fromarray(np.where(alpha >= 128, 255, 0).astype(np.uint8), mode="L")
        canvas.paste(resized, (offset_x, offset_y), mask)

        rgb_arr = np.array(canvas.convert("RGB"))
        pixels_565 = []
        for y in range(TARGET_H):
            for x in range(TARGET_W):
                pr, pg, pb = rgb_arr[y, x]
                if (pr, pg, pb) == CHROMA_KEY_RGB:
                    pixels_565.append(f"0x{CHROMA_KEY_565:04X}")
                else:
                    pixels_565.append(f"0x{rgb888_to_rgb565(pr, pg, pb):04X}")

        var_name = f"cat_r{r:02d}_f{c:02d}"
        row_names.append(var_name)

        hex_lines = [", ".join(pixels_565[i:i+16]) for i in range(0, len(pixels_565), 16)]
        frames_c_arrays.append(
            f"const uint16_t {var_name}[{TARGET_W * TARGET_H}] PROGMEM = {{\n  " +
            ",\n  ".join(hex_lines) +
            "\n};"
        )
    table_entries.append("  { " + ", ".join(row_names) + " }")

with open(OUTPUT_HEADER, "w", encoding="utf-8") as f:
    f.write("#pragma once\n#include <Arduino.h>\n\n")
    f.write(f"#define SPRITE_W {TARGET_W}\n")
    f.write(f"#define SPRITE_H {TARGET_H}\n")
    f.write(f"#define CHROMA_KEY 0x{CHROMA_KEY_565:04X}\n")
    f.write(f"#define NUM_STATES {ROWS}\n")
    f.write(f"#define FRAMES_PER_STATE {COLS}\n\n")
    f.write("\n\n".join(frames_c_arrays))
    f.write("\n\nconst uint16_t* const CAT_ANIMS[NUM_STATES][FRAMES_PER_STATE] = {\n")
    f.write(",\n".join(table_entries))
    f.write("\n};\n")

print(f"Gerado {OUTPUT_HEADER} com sucesso! ({ROWS * COLS} quadros de {TARGET_W}x{TARGET_H})")