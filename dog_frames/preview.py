import sys
from PIL import Image, ImageDraw, ImageFont
sheet = Image.open(sys.argv[1]).convert("RGBA")
out = sys.argv[2]
names = ["Parada","Andando","Correndo","Sentada","Dormindo","Pulando","Brincando","Espreguiçando","Apaixonada","Triste","Juntos"]
speed = [280,140,95,320,450,130,160,240,200,260,240]
CW, CH = 200, 112
S = 2  # escala da previa
try: font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 22)
except: font = ImageFont.load_default()
mask = Image.new("L", (240*S, 240*S), 0); ImageDraw.Draw(mask).ellipse((0,0,240*S-1,240*S-1), fill=255)
frames, durs = [], []
for r in range(11):
    n_loops = max(2, round(1800 / (speed[r]*4)))
    for loop in range(n_loops):
        for c in range(4):
            cell = sheet.crop((c*CW, r*CH, (c+1)*CW, (r+1)*CH))
            screen = Image.new("RGBA", (240, 240), (0,0,0,255))
            screen.alpha_composite(cell, (20, 64))
            screen = screen.resize((240*S, 240*S), Image.NEAREST)
            canvas = Image.new("RGB", (240*S+40, 240*S+80), (235,232,226))
            d = ImageDraw.Draw(canvas)
            d.ellipse((14, 14, 240*S+26, 240*S+26), fill=(40,40,40))  # moldura
            canvas.paste(screen.convert("RGB"), (20, 20), mask)
            d.text(((240*S+40)//2, 240*S+52), f"{r+1}. {names[r]}", fill=(60,40,30), font=font, anchor="mm")
            frames.append(canvas.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE))
            durs.append(speed[r])
frames[0].save(out, save_all=True, append_images=frames[1:], duration=durs, loop=0)
print(len(frames), "quadros")
