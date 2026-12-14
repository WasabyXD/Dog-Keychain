// ============================================================================
// CASE REDONDO DE CHAVEIRO - WAVESHARE ESP32-S3-TOUCH-LCD-1.28 + BATERIA LIPO
// Gera: Corpo Frontal (esquerda) + Fundo com Trava Snap-Fit (direita)
// ============================================================================

$fn = 96; // Suavidade das curvas

// --- 1. DIMENSÕES DO HARDWARE (ajuste aqui se necessário) ---
d_tela_ativa   = 33.4;  // Abertura frontal visível da tela (mm)
d_vidro        = 37.4;  // Assento do vidro frontal da Waveshare (mm)
d_pcb          = 38.6;  // Diâmetro externo da placa Waveshare (mm)
esp_bateria    = 6.0;   // Espessura máxima da bateria LiPo (mm)

// --- 2. DIMENSÕES DO CASE E FOLGAS ---
folga_radial   = 0.30;  // Folga interna para encaixe da PCB (mm)
parede         = 2.4;   // Espessura da parede lateral (mm)
parede_frontal = 1.4;   // Espessura da moldura frontal (mm)
parede_fundo   = 1.8;   // Espessura da tampa traseira (mm)

r_in           = (d_pcb / 2) + folga_radial; // 19.60 mm
r_ext          = r_in + parede;              // 22.00 mm (Diâmetro total = 44 mm)
h_frontal      = 9.0 + esp_bateria;          // Altura total do corpo frontal (15.0 mm)

// --- 3. PORTA USB-C (parte inferior, -Y) ---
usbc_larg      = 10.2;  // Largura para o plugue do cabo USB-C (mm)
usbc_alt       = 4.4;   // Altura para o plugue do cabo USB-C (mm)
usbc_z         = 6.4;   // Altura do centro do USB-C a partir da frente (mm)

// --- 4. ARGOLA DE CHAVEIRO (parte superior, +Y) ---
argola_r_ext   = 5.6;   // Raio externo da argola (mm)
argola_r_int   = 2.7;   // Raio do furo (5.4 mm de diâmetro)
argola_offset  = 3.0;   // Distância do centro da argola após a borda (mm)
argola_esp     = 5.0;   // Espessura da argola (mm)

// --- 5. FECHO SNAP-FIT (trava de encaixe rápido) ---
folga_snap     = 0.25;  // Folga entre a aba e a parede interna (mm)
prof_trava     = 0.65;  // Quanto o dente da trava entra na canaleta (mm)
r_aba          = r_in - folga_snap;

// ============================================================================
// MÓDULOS AUXILIARES
// ============================================================================

module setor_corte(ang, abertura, r, z0, h) {
    a1 = ang - abertura / 2;
    a2 = ang + abertura / 2;
    translate([0, 0, z0])
    linear_extrude(height = h)
    polygon([
        [0, 0],
        [r * 1.5 * cos(a1), r * 1.5 * sin(a1)],
        [r * 1.5 * cos((a1 + a2) / 2), r * 1.5 * sin((a1 + a2) / 2)],
        [r * 1.5 * cos(a2), r * 1.5 * sin(a2)]
    ]);
}

// ============================================================================
// PEÇA 1: CORPO FRONTAL (imprime com a frente virada para baixo, z = 0)
// ============================================================================

module tampa_frontal() {
    union() {
        difference() {
            // Cilindro externo com leve chanfro frontal
            union() {
                cylinder(h = 0.6, r1 = r_ext - 0.5, r2 = r_ext);
                translate([0, 0, 0.6])
                    cylinder(h = h_frontal - 0.6, r = r_ext);
            }

            // Abertura frontal da tela
            translate([0, 0, -0.1])
                cylinder(h = parede_frontal + 0.2, d = d_tela_ativa);

            // Degrau de assentamento do vidro
            translate([0, 0, parede_frontal])
                cylinder(h = 2.0, d = d_vidro);

            // Cavidade principal (PCB + Bateria)
            translate([0, 0, parede_frontal + 1.8])
                cylinder(h = h_frontal, r = r_in);

            // Canaleta interna do fecho snap-fit
            translate([0, 0, h_frontal - 2.8])
                cylinder(h = 1.4, r = r_in + prof_trava + 0.1);

            // Chanfro guia na borda traseira para facilitar o encaixe
            translate([0, 0, h_frontal - 1.4])
                cylinder(h = 1.45, r1 = r_in + prof_trava + 0.1, r2 = r_in + 0.15);

            // Abertura para o cabo USB-C (-Y)
            translate([0, -(r_in - 1.0), usbc_z])
            rotate([90, 0, 0])
            hull() {
                translate([-(usbc_larg - usbc_alt)/2, 0, 0])
                    cylinder(h = parede + 4, d = usbc_alt);
                translate([(usbc_larg - usbc_alt)/2, 0, 0])
                    cylinder(h = parede + 4, d = usbc_alt);
            }

            // Chanfro de abertura (para destravar o fundo com a unha/espátula)
            translate([r_ext - 0.2, 0, h_frontal - 0.3])
                cube([2.4, 7.0, 1.6], center = true);
        }

        // Argola de chaveiro no topo (+Y)
        difference() {
            union() {
                translate([0, r_ext + argola_offset, 0])
                    cylinder(h = argola_esp, r = argola_r_ext);
                translate([-argola_r_ext, r_ext - 2.5, 0])
                    cube([argola_r_ext * 2, argola_offset + 2.5, argola_esp]);
            }
            translate([0, r_ext + argola_offset, -0.1])
                cylinder(h = argola_esp + 0.2, r = argola_r_int);
            translate([0, 0, -0.1])
                cylinder(h = argola_esp + 0.2, r = r_in);
        }
    }
}

// ============================================================================
// PEÇA 2: TAMPA TRASEIRA REMOVÍVEL COM FECHO SNAP-FIT (z = 0 na mesa)
// ============================================================================

module tampa_traseira() {
    h_aba = 2.7; // Altura das abas de trava
    union() {
        // Disco base do fundo com borda chanfrada
        cylinder(h = 0.6, r1 = r_ext - 0.5, r2 = r_ext);
        translate([0, 0, 0.6])
            cylinder(h = parede_fundo - 0.6, r = r_ext);

        // Anel de abas flexíveis com dente de travamento
        difference() {
            translate([0, 0, parede_fundo])
            union() {
                // Pescoço flexível da aba
                cylinder(h = 1.1, r = r_aba);
                // Dente de trava (expande para encaixar na canaleta)
                translate([0, 0, 1.1])
                    cylinder(h = 0.8, r1 = r_aba, r2 = r_aba + prof_trava);
                // Rampa de entrada (guia o encaixe ao pressionar)
                translate([0, 0, 1.9])
                    cylinder(h = 0.8, r1 = r_aba + prof_trava, r2 = r_aba - 0.15);
            }

            // Oco interno das abas (deixa parede de 1.3 mm para flexionar sem quebrar)
            translate([0, 0, parede_fundo - 0.1])
                cylinder(h = h_aba + 0.3, r = r_aba - 1.3);

            // 4 cortes para dividir em 4 abas independentes (vão em 270° = USB-C)
            for (ang = [0, 90, 180, 270]) {
                setor_corte(ang, 44, r_ext + 2, parede_fundo - 0.1, h_aba + 0.4);
            }
        }
    }
}

// ============================================================================
// POSICIONAMENTO NA MESA DE IMPRESSÃO
// ============================================================================

tampa_frontal();
translate([r_ext * 2 + 6, 0, 0])
    tampa_traseira();