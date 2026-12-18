"""Recorta os 44 quadros (11 linhas x 4) das imagens 2x2, tira o fundo branco,
alinha e gera uma spritesheet 4x11 com celulas de 200x112 (fundo transparente)."""
import sys, os
import numpy as np
import cv2
from PIL import Image

SRC = sys.argv[1]          # pasta dog_frames
OUT = sys.argv[2]          # pasta de saida
os.makedirs(OUT, exist_ok=True)

CELL_W, CELL_H = 200, 112
ROWS = 11

def load_white(path):
    im = Image.open(path)
    if im.mode in ("RGBA", "LA", "P"):
        im = im.convert("RGBA")
        bg = Image.new("RGBA", im.size, (255, 255, 255, 255))
        bg.alpha_composite(im)
        im = bg
    return np.array(im.convert("RGB"))

def fg_mask(q):
    """Fundo = pixels quase brancos conectados a borda do quadrante."""
    mn = q.min(axis=2).astype(int)
    mx = q.max(axis=2).astype(int)
    white = ((mn > 222) & (mx - mn < 30)).astype(np.uint8)
    n, lab = cv2.connectedComponents(white, connectivity=4)
    border = np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))
    border = border[border != 0]           # 0 = pixels que nao sao brancos
    bg = np.isin(lab, border)
    fg = (~bg).astype(np.uint8)
    # remove sujeirinhas pequenas (mantem coracoes, lagrimas, zz)
    n, lab, stats, _ = cv2.connectedComponentsWithStats(fg, connectivity=8)
    min_area = q.shape[0] * q.shape[1] * 0.0004
    keep = np.zeros_like(fg)
    for i in range(1, n):
        if stats[i, cv2.CC_STAT_AREA] >= min_area:
            keep[lab == i] = 1
    return keep

def row_file(r):
    for ext in (".png", ".jpeg", ".jpg"):
        p = os.path.join(SRC, f"row{r:02d}{ext}")
        if os.path.exists(p):
            return p
    raise FileNotFoundError(f"row{r:02d}")

sheet = Image.new("RGBA", (CELL_W * 4, CELL_H * ROWS), (0, 0, 0, 0))
report = []
for r in range(1, ROWS + 1):
    img = load_white(row_file(r))
    H, W = img.shape[:2]
    hq, wq = H // 2, W // 2
    quads, masks = [], []
    for (y0, x0) in [(0, 0), (0, wq), (hq, 0), (hq, wq)]:
        q = img[y0:y0 + hq, x0:x0 + wq]
        m = fg_mask(q)
        quads.append(q); masks.append(m)
    # caixa comum (uniao) nas coordenadas locais do quadrante -> preserva o
    # posicionamento que a IA deu, evitando que o cachorro "pule" entre quadros
    ys, xs = np.where(np.any(np.stack(masks), axis=0))
    pad = 4
    y1, y2 = max(ys.min() - pad, 0), min(ys.max() + pad + 1, hq)
    x1, x2 = max(xs.min() - pad, 0), min(xs.max() + pad + 1, wq)
    bw, bh = x2 - x1, y2 - y1
    scale = min(CELL_W / bw, CELL_H / bh)
    nw, nh = max(1, round(bw * scale)), max(1, round(bh * scale))
    report.append((r, W, H, bw, bh, nw, nh, round(scale, 3)))
    for c, (q, m) in enumerate(zip(quads, masks)):
        rgb = q[y1:y2, x1:x2].astype(np.float32) / 255.0
        a = m[y1:y2, x1:x2].astype(np.float32)
        a = cv2.GaussianBlur(a, (3, 3), 0)  # suaviza a borda antes de reduzir
        prem = rgb * a[..., None]          # cor "pre-multiplicada" = sobre fundo preto
        prem_s = cv2.resize(prem, (nw, nh), interpolation=cv2.INTER_AREA)
        a_s = cv2.resize(a, (nw, nh), interpolation=cv2.INTER_AREA)
        keep = a_s >= 0.5
        # a tela desenha sobre preto: usar a cor pre-multiplicada deixa a borda suave
        out = np.zeros((nh, nw, 4), np.uint8)
        out[..., :3] = np.clip(prem_s * 255 + 0.5, 0, 255).astype(np.uint8)
        out[..., 3] = np.where(keep, 255, 0)
        cell = Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0))
        cell.paste(Image.fromarray(out, "RGBA"), ((CELL_W - nw) // 2, (CELL_H - nh) // 2))
        sheet.paste(cell, (c * CELL_W, (r - 1) * CELL_H))

sheet.save(os.path.join(OUT, "spritesheet.png"))
for line in report:
    print("row%02d src=%dx%d caixa=%dx%d -> %dx%d escala=%s" % line)
