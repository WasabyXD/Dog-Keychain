// ============================================================================
// CHAVEIRO ESP32-S3-LCD-1.28 (WAVESHARE) - CARA DE GATO + GRAVAÇÃO CNC
// ============================================================================
$fn = 96;

// --- DIMENSÕES DA PLACA E BATERIA ---
pcb_diam         = 39.0;  // Diâmetro da placa Waveshare 1.28" (38.6 mm + folga)
lcd_vis_diam     = 33.4;  // Abertura frontal da tela redonda
wall             = 2.4;   // Espessura da parede lateral
front_thickness  = 1.6;   // Espessura da moldura frontal
cavity_depth     = 12.5;  // Altura interna (placa + bateria LiPo compacta)

// --- DIMENSÕES DO CORPO EM CARA DE GATO ---
head_diam        = pcb_diam + 2 * wall; // 43.8 mm6
head_r           = head_diam / 2;
lid_thickness    = 2.2;   // Espessura da tampa inferior
total_h          = front_thickness + cavity_depth + lid_thickness;

// --- ENCAIXE SNAP-FIT DA TAMPA INFERIOR ---
lid_clearance    = 0.22;  // Folga radial da tampa (ajuste conforme sua impressora)
snap_depth       = 0.65;  // Profundidade da trava
snap_h           = 1.4;   // Altura do ressalto da trava

// --- CONFIGURAÇÃO DO DESENHO CNC NA TAMPA INFERIOR ---
gravacao_tam     = 26.0;  // Largura/altura total do desenho na tampa (mm)
gravacao_prof    = 0.6;   // Profundidade do baixo-relevo (mm)
gravacao_largura = 0.65;  // Largura do traço da gravação (mm)

// --- CONFIGURAÇÃO DA PATINHA NA TAMPA INFERIOR ---
patinha_altura   = 26.0;  // Altura total da patinha centralizada na tampa (mm)
gravacao_prof    = 0.6;   // Profundidade do baixo-relevo (mm)
gravacao_largura = 0.65;  // Largura do traço da gravação (mm)

// --- SELETOR DE PEÇAS PARA EXPORTAÇÃO (.STL) ---
mostrar_corpo = true;
mostrar_tampa = true;

if (mostrar_corpo) {
    translate([mostrar_tampa ? -(head_r + 8) : 0, 0, 0])
        corpo_cara_gato();
}

if (mostrar_tampa) {
    translate([mostrar_corpo ? (head_r + 8) : 0, 0, 0])
        tampa_inferior_cnc();
}

// ============================================================================
// MÓDULO 1: CORPO PRINCIPAL (CARA DE GATO COM ORELHAS LATERAIS)
// ============================================================================
module silhueta_gato_2d() {
    union() {
        // Cabeça circular limpa (sem bochechas laterais)
        circle(d = head_diam);

        // Orelhas esquerda e direita inclinadas para as laterais
        for (lado = [-1, 1]) {
            hull() {
                // Base interna (deixa a testa mais aberta entre as orelhas)
                translate([lado * 7.5, head_r * 0.70])
                    circle(r = 2.6);
                // Base externa (desce um pouco mais na lateral da cabeça)
                translate([lado * 18.2, head_r * 0.18])
                    circle(r = 2.8);
                // Ponta afilada projetada para fora (~33° da vertical)
                translate([lado * 24.5, head_r + 5.8])
                    circle(r = 1.6);
            }
        }
    }
}

module corpo_cara_gato() {
    difference() {
        union() {
            // Extrusão principal do corpo (impresso com a frente virada para a mesa)
            linear_extrude(height = total_h, convexity = 6)
                silhueta_gato_2d();

            // Argola reforçada para chaveiro centralizada no topo entre as orelhas
            translate([0, head_r + 2.6, 0])
                difference() {
                    hull() {
                        cylinder(d = 8.4, h = 4.2);
                        translate([0, -3.5, 0])
                            cylinder(d = 9.0, h = 4.2);
                    }
                    translate([0, 0.4, -0.1])
                        cylinder(d = 4.2, h = 4.5);
                }
        }

        // 1. Abertura circular frontal para a tela LCD 1.28"
        translate([0, 0, -0.1])
            cylinder(d = lcd_vis_diam, h = front_thickness + 0.3);

        // 2. Cavidade interna cilíndrica para a placa Waveshare + bateria LiPo
        translate([0, 0, front_thickness])
            cylinder(d = pcb_diam, h = cavity_depth + lid_thickness + 0.2);

        // 3. Rebaixo interno para encaixe da tampa inferior
        translate([0, 0, total_h - lid_thickness])
            cylinder(d = pcb_diam + 1.2, h = lid_thickness + 0.2);

        // 4. Canaleta interna para travamento snap-fit da tampa
        translate([0, 0, total_h - lid_thickness - snap_h - 0.6])
            cylinder(d = pcb_diam + 2 * snap_depth, h = snap_h);

        // 5. Abertura inferior para o conector USB-C (alinhado logo atrás do LCD)
        translate([0, -head_r - 1.0, front_thickness + 2.4])
            rotate([-90, 0, 0])
                hull() {
                    translate([-3.0, 0, 0]) cylinder(d = 3.8, h = 8.0);
                    translate([ 3.0, 0, 0]) cylinder(d = 3.8, h = 8.0);
                }
       

        // 7. Chanfro traseiro na borda para facilitar abrir a tampa com a unha
        translate([0, -(pcb_diam / 2 + 0.6), total_h])
            cube([7.0, 3.0, 1.4], center = true);
    }
}

// ============================================================================
// MÓDULO 2: INTERPOLAÇÃO DE ARCOS G02/G03 E GEOMETRIA DO "tcn - t2.CNC"
// ============================================================================
function arc_pts(p0, p1, r, cw = true, steps = 14) =
    let(
        dx = p1[0] - p0[0],
        dy = p1[1] - p0[1],
        L  = norm([dx, dy]),
        h  = sqrt(max(0, r * r - (L * L) / 4)),
        mx = (p0[0] + p1[0]) / 2,
        my = (p0[1] + p1[1]) / 2,
        cx = cw ? (mx + h * dy / L) : (mx - h * dy / L),
        cy = cw ? (my - h * dx / L) : (my + h * dx / L),
        a0 = atan2(p0[1] - cy, p0[0] - cx),
        a1 = atan2(p1[1] - cy, p1[0] - cx),
        da_raw = a1 - a0,
        da = cw
            ? ((da_raw > 0) ? da_raw - 360 : da_raw)
            : ((da_raw < 0) ? da_raw + 360 : da_raw)
    )
    [ for (i = [1 : steps]) [cx + r * cos(a0 + da * i / steps), cy + r * sin(a0 + da * i / steps)] ];

// --- Caminhos extraídos do G-Code (excluindo o quadrado 0..175) ---
cnc_parte_central_dir = concat(
    [[72.5, 85]],
    arc_pts([72.5, 85], [82.5, 90], 10, true, 12),
    arc_pts([82.5, 90], [90, 85], 10, true, 12),
    [[97.5, 75]],
    arc_pts([97.5, 75], [100, 75], 7.5, false, 8),
    arc_pts([100, 75], [105, 65], 15, true, 12),
    [[115, 43]],
    arc_pts([115, 43], [100, 35], 10, true, 14),
    [[97.5, 40]],
    arc_pts([97.5, 40], [92.5, 40], 5, false, 10),
    arc_pts([92.5, 40], [72.5, 35], 32.5, true, 16)
);

cnc_parte_central_esq = concat(
    [[72.5, 85]],
    arc_pts([72.5, 85], [62.5, 90], 10, false, 12),
    arc_pts([62.5, 90], [55, 85], 10, false, 12),
    [[47.5, 75]],
    arc_pts([47.5, 75], [45, 75], 7.5, true, 8),
    arc_pts([45, 75], [40, 65], 15, false, 12),
    [[30, 43]],
    arc_pts([30, 43], [45, 35], 10, false, 14),
    [[47.5, 40]],
    arc_pts([47.5, 40], [52.5, 40], 5, true, 10),
    arc_pts([52.5, 40], [72.5, 35], 32.5, false, 16)
);

cnc_gominho_1 = concat(
    [[22, 110]],
    arc_pts([22, 110], [33, 115], 7.5, true, 12),
    arc_pts([33, 115], [40.5, 110], 7.5, true, 12),
    [[40.5, 90]],
    arc_pts([40.5, 90], [33, 82.5], 7.5, true, 12),
    arc_pts([33, 82.5], [22, 90], 7.5, true, 12),
    [[22, 110]]
);

cnc_gominho_2 = concat(
    [[50, 130]],
    arc_pts([50, 130], [61, 135], 7.5, true, 12),
    arc_pts([61, 135], [68.5, 130], 7.5, true, 12),
    [[68.5, 110]],
    arc_pts([68.5, 110], [61, 102.5], 7.5, true, 12),
    arc_pts([61, 102.5], [50, 110], 7.5, true, 12),
    [[50, 130]]
);

cnc_gominho_3 = concat(
    [[80, 130]],
    arc_pts([80, 130], [91, 135], 7.5, true, 12),
    arc_pts([91, 135], [98.5, 130], 7.5, true, 12),
    [[98.5, 110]],
    arc_pts([98.5, 110], [91, 102.5], 7.5, true, 12),
    arc_pts([91, 102.5], [80, 110], 7.5, true, 12),
    [[80, 130]]
);

cnc_gominho_4 = concat(
    [[108, 110]],
    arc_pts([108, 110], [119, 115], 7.5, true, 12),
    arc_pts([119, 115], [126.5, 110], 7.5, true, 12),
    [[126.5, 90]],
    arc_pts([126.5, 90], [119, 82.5], 7.5, true, 12),
    arc_pts([119, 82.5], [108, 90], 7.5, true, 12),
    [[108, 110]]
);

cnc_contorno = concat(
    [[22.5, 10]],
    arc_pts([22.5, 10], [10, 75], 150, false, 18),
    arc_pts([10, 75], [10, 77], 10, true, 6),
    [[10, 105]],
    arc_pts([10, 105], [40, 135], 30, true, 16),
    arc_pts([40, 135], [72.5, 150], 20, true, 16),
    arc_pts([72.5, 150], [105, 135], 20, true, 16),
    arc_pts([105, 135], [137.5, 105], 30, true, 16),
    [[137.5, 77]],
    arc_pts([137.5, 77], [137.5, 75], 10, true, 6),
    arc_pts([137.5, 75], [125, 10], 150, false, 18)
);



CNC_TODOS_CAMINHOS = [
    cnc_parte_central_dir,
    cnc_parte_central_esq,
    cnc_gominho_1,
    cnc_gominho_2,
    cnc_gominho_3,
    cnc_gominho_4,
    cnc_contorno,
];

module desenho_cnc_exterior() {
    paw_cx = 73.75;
    paw_cy = 80.0;
    escala = patinha_altura / 140.0;

    mirror([1, 0, 0]) {
        scale([escala, escala]) {
            translate([-paw_cx, -paw_cy]) {
                for (caminho = CNC_TODOS_CAMINHOS) {
                    for (i = [0 : len(caminho) - 2]) {
                        hull() {
                            translate(caminho[i])
                                circle(d = gravacao_largura / escala);
                            translate(caminho[i + 1])
                                circle(d = gravacao_largura / escala);
                        }
                    }
                }
                polygon(points = cnc_gominho_3);
            }
        }
    }
}

// ============================================================================
// MÓDULO 3: TAMPA INFERIOR REMOVÍVEL COM TRAVAS SNAP-FIT
// ============================================================================
module tampa_inferior_cnc() {
    tampa_diam = (pcb_diam + 1.2) - 2 * lid_clearance;
    aba_diam   = pcb_diam - 2 * lid_clearance;

    difference() {
        union() {
            // Disco base da tampa (Z = 0 é a face exterior visível do chaveiro)
            cylinder(d = tampa_diam, h = lid_thickness);

            // 3 abas flexíveis de encaixe rápido (snap-fit)
            for (ang = [30, 150, 270]) {
                rotate([0, 0, ang]) {
                    translate([0, 0, lid_thickness])
                        intersection() {
                            difference() {
                                cylinder(d = aba_diam, h = snap_h + 1.0);
                                translate([0, 0, -0.1])
                                    cylinder(d = aba_diam - 2.4, h = snap_h + 1.2);
                            }
                            translate([-5.5, 0, 0])
                                cube([11.0, aba_diam, snap_h + 1.2]);
                        }

                    translate([0, 0, lid_thickness + 0.5])
                        intersection() {
                            difference() {
                                cylinder(d = aba_diam + 2 * snap_depth, h = snap_h - 0.15);
                                translate([0, 0, -0.1])
                                    cylinder(d = aba_diam - 2.4, h = snap_h + 0.2);
                            }
                            translate([-4.5, 0, 0])
                                cube([9.0, aba_diam + 2, snap_h]);
                        }
                }
            }
        }

        // Gravação do desenho CNC na face exterior (Z = 0)
        translate([0, 0, -0.05])
            linear_extrude(height = gravacao_prof + 0.05, convexity = 10)
                desenho_cnc_exterior();
    }
}