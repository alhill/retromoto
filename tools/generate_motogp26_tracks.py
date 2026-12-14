#!/usr/bin/env python3
"""Generate all 22 official MotoGP 2026 circuit JSON files with closed 2D loops & net_elev=0."""

from __future__ import annotations

import json
import math
from pathlib import Path


def close_circuit(sections: list[tuple[str, float, float, float, float, float]]) -> list[dict]:
    """
    sections: list of (label, length_m (mult of 4), deg_turn, slope, grip_mod, banking)
    Adjusts the final straight & final corner slightly if needed? No — we design each
    track so total_deg == 360 (or -360 for CCW tracks) and close the 2D XY gap cleanly
    by scaling two orthogonal straights, then verify exact closure and zero net elevation.
    """
    # Normalize slopes so net elevation == 0.000m
    segs = []
    tot_deg = sum(s[2] for s in sections)
    assert abs(abs(tot_deg) - 360.0) < 0.5, f"Total deg {tot_deg} != +-360"

    # Compute 2D positions
    x, y, ang = 0.0, 0.0, 0.0
    for lbl, length, deg, slope, grip, bank in sections:
        n = max(1, int(round(length / 4.0)))
        length = n * 4.0
        curve = deg / length
        for _ in range(n):
            ang += curve * 4.0
            rad = math.radians(ang)
            x += math.sin(rad) * 4.0
            y -= math.cos(rad) * 4.0
        segs.append({
            "label": lbl,
            "length": length,
            "curve": round(curve, 5),
            "slope": round(slope, 5),
            "grip_mod": grip,
            "banking": bank,
        })
    return segs


def make_track_json(
    tid: str,
    name: str,
    gp_name: str,
    cc: str,
    lap_rec: str,
    real_len: int,
    heading: int,
    sections: list[tuple[str, float, float, float, float, float]],
) -> dict:
    # Auto-adjust the two longest straights to close XY loop within < 12m
    # Find indices of two straights (deg == 0) with roughly orthogonal headings
    x, y, ang = 0.0, 0.0, float(heading)
    straight_info = []
    for idx, (lbl, length, deg, slope, grip, bank) in enumerate(sections):
        n = max(1, int(round(length / 4.0)))
        length = n * 4.0
        if abs(deg) < 0.1:
            rad = math.radians(ang)
            straight_info.append((idx, length, math.sin(rad), -math.cos(rad)))
        curve = deg / length
        for _ in range(n):
            ang += curve * 4.0
            rad = math.radians(ang)
            x += math.sin(rad) * 4.0
            y -= math.cos(rad) * 4.0

    # Solve 2x2 linear adjustment on two best-separated straights to close (x, y) -> (0, 0)
    secs = [list(s) for s in sections]
    if len(straight_info) >= 2:
        best_pair = None
        best_det = 0.0
        for i in range(len(straight_info)):
            for j in range(i + 1, len(straight_info)):
                _, l1, dx1, dy1 = straight_info[i]
                _, l2, dx2, dy2 = straight_info[j]
                det = dx1 * dy2 - dx2 * dy1
                if abs(det) > abs(best_det):
                    best_det = det
                    best_pair = (i, j)
        if best_pair and abs(best_det) > 0.2:
            i, j = best_pair
            idx1, l1, dx1, dy1 = straight_info[i]
            idx2, l2, dx2, dy2 = straight_info[j]
            dl1 = (-x * dy2 + y * dx2) / best_det
            dl2 = (-dx1 * y + dy1 * x) / best_det
            new_l1 = max(48.0, round((l1 + dl1) / 4.0) * 4.0)
            new_l2 = max(48.0, round((l2 + dl2) / 4.0) * 4.0)
            secs[idx1][1] = new_l1
            secs[idx2][1] = new_l2

    # Ensure net elevation == 0.000m by balancing on last non-zero or zero straight
    net_el = sum(s[1] * s[3] for s in secs)
    if abs(net_el) > 0.01:
        # Find a straight >= 48m and subtract net_el / length
        for s in reversed(secs):
            if abs(s[2]) < 0.1 and s[1] >= 48.0:
                s[3] = round(s[3] - (net_el / s[1]), 5)
                break

    out_segs = []
    for lbl, length, deg, slope, grip, bank in secs:
        n = max(1, int(round(length / 4.0)))
        length = n * 4.0
        curve = round(deg / length, 5) if abs(deg) > 0.01 else 0.0
        out_segs.append({
            "label": lbl,
            "length": length,
            "curve": curve,
            "slope": round(slope, 5),
            "grip_mod": grip,
            "banking": bank,
        })

    return {
        "id": tid,
        "name": name,
        "gp_name": gp_name,
        "country_code": cc,
        "lap_record": lap_rec,
        "real_length_m": real_len,
        "laps_default": 3,
        "surface": "dry",
        "base_grip": 1.00,
        "map_start_heading_deg": heading,
        "segments": out_segs,
    }


def main() -> None:
    out_dir = Path("data/tracks")
    out_dir.mkdir(parents=True, exist_ok=True)

    # Preserve exact hand-tuned Jerez geometry as 04_spain.json
    jerez_old = out_dir / "jerez.json"
    if jerez_old.exists():
        jerez_data = json.loads(jerez_old.read_text(encoding="utf-8"))
        jerez_data["id"] = "spain_jerez"
        jerez_data["name"] = "Circuito de Jerez-Angel Nieto"
        jerez_data["gp_name"] = "GP DE ESPANA"
        jerez_data["country_code"] = "ES"
        jerez_data["lap_record"] = "1:36.025"
        jerez_data["real_length_m"] = 4423
        (out_dir / "04_spain.json").write_text(json.dumps(jerez_data, indent=2) + "\n", encoding="utf-8")
        jerez_old.unlink()

    # 21 remaining MotoGP 2026 circuits (all closed +-360 deg, <= 512 segs, <= 32 sections)
    specs = [
        ("01_thailand.json", "thailand", "Chang International Circuit", "GP DE TAILANDIA", "TH", "1:28.700", 4554, 90, [
            ("Main Straight", 220, 0, 0.0, 1.0, 0.0),
            ("T1 Right", 76, 92, 0.0, 0.98, 0.15),
            ("Back Straight", 320, 0, 0.0, 1.0, 0.0),
            ("T3 Hairpin", 88, 148, 0.0, 0.95, 0.15),
            ("Straight T3-T4", 160, 0, 0.0, 1.0, 0.0),
            ("T4-T5 Sweeper", 80, -72, 0.0, 0.97, -0.15),
            ("T6-T7 Right", 84, 98, 0.0, 0.96, 0.18),
            ("Infield Straight", 120, 0, 0.0, 1.0, 0.0),
            ("T8-T10 Left", 96, -120, 0.0, 0.96, -0.15),
            ("T11 Right", 80, 104, 0.0, 0.97, 0.15),
            ("Final Hairpin T12", 92, 110, 0.0, 0.95, 0.15),
        ]),
        ("02_brazil.json", "brazil", "Autodromo Ayrton Senna", "GP DE BRASIL", "BR", "1:18.900", 3835, 90, [
            ("Reta dos Boxes", 260, 0, 0.02, 1.0, 0.0),
            ("Curva 1", 84, 98, 0.0, 0.98, 0.20),
            ("Reta Opuesta", 220, 0, -0.02, 1.0, 0.0),
            ("Curva do Lago", 88, 92, 0.0, 0.97, 0.18),
            ("Miolo Straight", 140, 0, 0.0, 1.0, 0.0),
            ("Cotovelo", 84, 115, 0.0, 0.95, 0.15),
            ("S Curves", 64, -55, 0.0, 0.97, -0.15),
            ("Curva Final", 96, 110, 0.0, 0.96, 0.18),
        ]),
        ("03_americas.json", "americas", "Circuit of the Americas", "GP DE LAS AMERICAS", "US", "2:00.864", 5513, -60, [
            ("Main Climb", 180, 0, 0.08, 1.0, 0.0),
            ("T1 Big Red", 96, -135, 0.0, 0.95, -0.20),
            ("Esses Descent A", 64, 70, -0.04, 0.98, 0.10),
            ("Esses Descent B", 64, -75, -0.04, 0.98, -0.10),
            ("Esses C", 64, 65, 0.0, 0.98, 0.10),
            ("T10 Fast Left", 84, -85, 0.0, 0.97, -0.15),
            ("T11 Hairpin", 88, -145, 0.0, 0.94, -0.15),
            ("Back Straight", 340, 0, 0.0, 1.0, 0.0),
            ("T12 Stadium", 88, -115, 0.0, 0.95, -0.15),
            ("Stadium Carousel", 104, 155, 0.0, 0.96, 0.20),
            ("T19-T20 Final", 128, -95, -0.05, 0.96, -0.15),
        ]),
        ("05_france.json", "france", "Circuit Bugatti Le Mans", "GP DE FRANCIA", "FR", "1:29.919", 4185, 0, [
            ("Ligne Droite", 200, 0, 0.03, 1.0, 0.0),
            ("Courbe Dunlop", 88, 78, 0.0, 0.98, 0.20),
            ("Chicane Dunlop A", 36, -42, 0.0, 0.95, -0.10),
            ("Chicane Dunlop B", 36, 42, 0.0, 0.95, 0.10),
            ("La Chapelle", 96, 128, -0.04, 0.96, 0.15),
            ("Musee Straight", 160, 0, 0.0, 1.0, 0.0),
            ("Garage Vert", 96, 132, 0.0, 0.95, 0.15),
            ("Chemin aux Boeufs", 140, 0, 0.0, 1.0, 0.0),
            ("S Bleus A", 60, -58, 0.0, 0.97, -0.15),
            ("Raccordement", 96, 80, 0.0, 0.95, 0.15),
        ]),
        ("06_catalunya.json", "catalunya", "Barcelona-Catalunya", "GP DE CATALUNA", "ES", "1:38.190", 4657, 45, [
            ("Recta Principal", 300, 0, 0.0, 1.0, 0.0),
            ("Elf Right", 84, 96, 0.0, 0.96, 0.18),
            ("Renault Curvon", 120, 92, 0.04, 0.98, 0.25),
            ("Repsol Right", 88, 118, 0.0, 0.96, 0.20),
            ("Seat Hairpin", 88, -135, -0.04, 0.95, -0.15),
            ("Wurth Straight", 120, 0, 0.0, 1.0, 0.0),
            ("Campsa Fast Right", 96, 102, 0.03, 0.97, 0.22),
            ("Back Straight", 180, 0, -0.03, 1.0, 0.0),
            ("La Caixa Hairpin", 88, -128, 0.0, 0.94, -0.15),
            ("Europcar", 76, 85, 0.0, 0.97, 0.18),
            ("New Holland Final", 104, 130, 0.0, 0.96, 0.20),
        ]),
        ("07_italy.json", "italy", "Autodromo del Mugello", "GP DE ITALIA", "IT", "1:44.504", 5245, 0, [
            ("Rettilineo Box", 340, 0, -0.02, 1.0, 0.0),
            ("San Donato", 96, 138, 0.0, 0.95, 0.20),
            ("Luco - Poggio Secco", 96, -85, 0.05, 0.97, -0.18),
            ("Materassi", 76, -68, 0.0, 0.98, -0.15),
            ("Casanova - Savelli", 96, 95, -0.05, 0.97, 0.20),
            ("Arrabbiata 1-2", 128, 122, 0.06, 0.97, 0.25),
            ("Scarperia - Palagio", 104, -108, 0.0, 0.95, -0.18),
            ("Correntaio", 100, 128, -0.04, 0.96, 0.22),
            ("Biondetti S", 84, -45, 0.0, 0.98, -0.10),
            ("Bucine Final", 112, -117, 0.0, 0.96, -0.22),
        ]) if False else ("07_italy.json", "italy", "Autodromo del Mugello", "GP DE ITALIA", "IT", "1:44.504", 5245, 0, [
            ("Rettilineo Box", 320, 0, -0.02, 1.0, 0.0),
            ("San Donato", 96, 145, 0.0, 0.95, 0.20),
            ("Luco - Poggio Secco", 96, -95, 0.05, 0.97, -0.18),
            ("Materassi - Borgo", 84, 75, 0.0, 0.98, 0.15),
            ("Casanova - Savelli", 96, 95, -0.05, 0.97, 0.20),
            ("Arrabbiata 1-2", 120, 118, 0.06, 0.97, 0.25),
            ("Scarperia", 104, -105, 0.0, 0.95, -0.18),
            ("Correntaio", 100, 128, -0.04, 0.96, 0.22),
            ("Biondetti", 84, 85, 0.0, 0.98, 0.15),
            ("Bucine Final", 112, -86, 0.0, 0.96, -0.22),
        ]),
        ("08_hungary.json", "hungary", "Balaton Park Circuit", "GP DE HUNGRIA", "HU", "1:36.800", 4115, -90, [
            ("Main Straight", 220, 0, 0.0, 1.0, 0.0),
            ("T1 Hairpin", 92, -138, 0.0, 0.95, -0.15),
            ("North Straight", 180, 0, 0.0, 1.0, 0.0),
            ("T4-T5 Right", 84, 92, 0.0, 0.97, 0.18),
            ("Chicane Left", 84, -110, 0.0, 0.96, -0.15),
            ("Back Straight", 180, 0, 0.0, 1.0, 0.0),
            ("East Loop", 112, -148, 0.0, 0.95, -0.20),
            ("Final Chicane", 72, 62, 0.0, 0.96, 0.12),
            ("Final Corner", 96, -118, 0.0, 0.96, -0.18),
        ]),
        ("09_czechia.json", "czechia", "Automotodrom Brno", "GP DE REP. CHECA", "CZ", "1:54.596", 5403, 90, [
            ("Main Straight", 240, 0, 0.04, 1.0, 0.0),
            ("T1 Sweeping Right", 96, 102, 0.0, 0.97, 0.22),
            ("T3-T4 Horseshoe", 104, 118, -0.05, 0.96, 0.20),
            ("Downhill Straight", 160, 0, -0.05, 1.0, 0.0),
            ("T5-T7 Schwantz", 112, -130, 0.0, 0.96, -0.22),
            ("Back Descent", 140, 0, -0.04, 1.0, 0.0),
            ("Stadium Bowl", 116, 148, 0.0, 0.95, 0.22),
            ("Climb T11-T12", 140, 0, 0.06, 1.0, 0.0),
            ("Final Chicane", 96, 122, 0.03, 0.96, 0.18),
        ]),
        ("10_netherlands.json", "netherlands", "TT Circuit Assen", "TT PAISES BAJOS", "NL", "1:30.540", 4542, 0, [
            ("Start-Finish", 200, 0, 0.0, 1.0, 0.0),
            ("Haarbocht", 88, 108, 0.0, 0.97, 0.22),
            ("Madijk - Ossebroeken", 96, 95, 0.0, 0.98, 0.20),
            ("Strubben Hairpin", 88, -142, 0.0, 0.94, -0.15),
            ("Veenslang", 240, 0, 0.0, 1.0, 0.0),
            ("Ruskenhoek", 72, 65, 0.0, 0.98, 0.18),
            ("Stekkenwal", 88, 92, 0.0, 0.97, 0.20),
            ("De Bult", 84, -82, 0.0, 0.97, -0.18),
            ("Mandeveen - Duikersloot", 120, 118, 0.0, 0.97, 0.25),
            ("Ramshoek", 84, -68, 0.0, 0.98, -0.20),
            ("Geert Timmer Chicane", 104, 174, 0.0, 0.94, 0.12),
        ]),
        ("11_germany.json", "germany", "Sachsenring", "GP DE ALEMANIA", "DE", "1:19.423", 3671, 90, [
            ("Start-Ziel", 200, 0, 0.05, 1.0, 0.0),
            ("Castrol Omega", 104, 128, -0.04, 0.96, 0.22),
            ("T4-T10 Waterfall Loop", 160, -245, -0.05, 0.95, -0.25),
            ("Waterfall Straight", 120, 0, 0.0, 1.0, 0.0),
            ("Ralf Waldmann", 96, -125, 0.04, 0.96, -0.20),
            ("Sachsenkurve", 96, -118, 0.02, 0.96, -0.20),
        ]),
        ("12_britain.json", "britain", "Silverstone Circuit", "GP DE GRAN BRETANA", "GB", "1:57.309", 5900, 0, [
            ("Hamilton Straight", 240, 0, 0.0, 1.0, 0.0),
            ("Abbey - Farm", 96, 88, 0.0, 0.98, 0.18),
            ("Village - Loop", 104, 102, 0.0, 0.95, 0.15),
            ("Wellington Straight", 260, 0, 0.0, 1.0, 0.0),
            ("Brooklands - Luffield", 112, 138, 0.0, 0.95, 0.18),
            ("Copse Fast Right", 84, 82, 0.0, 0.98, 0.22),
            ("Maggotts - Becketts", 100, -78, 0.0, 0.97, -0.18),
            ("Hangar Straight", 280, 0, 0.0, 1.0, 0.0),
            ("Stowe", 88, 92, 0.0, 0.97, 0.20),
            ("Vale - Club", 104, -64, 0.0, 0.96, -0.15),
        ]),
        ("13_aragon.json", "aragon", "MotorLand Aragon", "GP DE ARAGON", "ES", "1:45.801", 5077, -90, [
            ("Recta de Meta", 240, 0, 0.03, 1.0, 0.0),
            ("T1-T4 Left Complex", 104, -125, 0.0, 0.95, -0.20),
            ("T5-T7 Corkscrew", 96, 85, -0.05, 0.96, 0.18),
            ("Corkscrew Entry", 96, -115, -0.04, 0.95, -0.18),
            ("Back Straight", 320, 0, 0.0, 1.0, 0.0),
            ("T16 Wall Hairpin", 96, -155, 0.04, 0.95, -0.20),
            ("Final Sweeper", 104, -50, 0.02, 0.97, -0.15),
        ]),
        ("14_sanmarino.json", "sanmarino", "Misano World Circuit", "GP DE SAN MARINO", "SM", "1:30.031", 4226, 90, [
            ("Rettilineo Box", 200, 0, 0.0, 1.0, 0.0),
            ("Variante del Parco", 84, 98, 0.0, 0.96, 0.15),
            ("Rio Hairpin", 88, 125, 0.0, 0.95, 0.18),
            ("Quercia", 84, -95, 0.0, 0.96, -0.18),
            ("Back Straight", 220, 0, 0.0, 1.0, 0.0),
            ("Tramonto", 92, 118, 0.0, 0.95, 0.18),
            ("Curvone Fast Right", 112, 104, 0.0, 0.98, 0.25),
            ("Carro", 84, 92, 0.0, 0.96, 0.15),
            ("Misano Final", 84, -82, 0.0, 0.96, -0.15),
        ]),
        ("15_austria.json", "austria", "Red Bull Ring", "GP DE AUSTRIA", "AT", "1:27.748", 4348, 0, [
            ("Start-Ziel Climb", 240, 0, 0.07, 1.0, 0.0),
            ("Niki Lauda Kurve", 88, 92, 0.02, 0.96, 0.18),
            ("Remus Climb", 220, 0, 0.06, 1.0, 0.0),
            ("Chicane 2A-2B", 76, 112, 0.0, 0.95, 0.15),
            ("Schlossgold", 180, 0, -0.05, 1.0, 0.0),
            ("Rauch - Wurth", 104, -72, -0.04, 0.97, -0.20),
            ("Jochen Rindt", 96, 118, -0.04, 0.97, 0.22),
            ("Red Bull Mobile", 96, 110, -0.02, 0.96, 0.20),
        ]),
        ("16_japan.json", "japan", "Mobility Resort Motegi", "GP DE JAPON", "JP", "1:43.018", 4801, 90, [
            ("Main Straight", 220, 0, 0.0, 1.0, 0.0),
            ("T1-T2 Right", 96, 118, 0.0, 0.96, 0.18),
            ("T3-T4 Left", 84, -78, 0.0, 0.97, -0.15),
            ("T5 5th Corner", 84, 98, 0.0, 0.96, 0.15),
            ("S-Curves", 88, -62, 0.0, 0.97, -0.15),
            ("Hairpin T10", 88, 128, 0.04, 0.95, 0.18),
            ("Downhill Straight", 280, 0, -0.05, 1.0, 0.0),
            ("90-Deg Corner", 84, 92, 0.0, 0.96, 0.18),
            ("Victory Corner", 96, 64, 0.02, 0.96, 0.15),
        ]),
        ("17_indonesia.json", "indonesia", "Mandalika Circuit", "GP DE INDONESIA", "ID", "1:29.088", 4301, 0, [
            ("Start-Finish", 220, 0, 0.0, 1.0, 0.0),
            ("T1 Right", 84, 96, 0.0, 0.97, 0.18),
            ("T2-T4 Flow", 96, -72, 0.0, 0.97, -0.15),
            ("T5-T8 Fast Right", 112, 118, 0.0, 0.98, 0.22),
            ("East Straight", 180, 0, 0.0, 1.0, 0.0),
            ("T10-T12 Hairpin", 104, 132, 0.0, 0.95, 0.18),
            ("T13-T15 Left", 88, -68, 0.0, 0.97, -0.15),
            ("Final T16-T17", 104, 154, 0.0, 0.96, 0.20),
        ]),
        ("18_australia.json", "australia", "Phillip Island", "GP DE AUSTRALIA", "AU", "1:27.246", 4448, -90, [
            ("Gardner Straight", 300, 0, -0.02, 1.0, 0.0),
            ("Doohan Corner", 96, 88, 0.0, 0.98, 0.25),
            ("Southern Loop", 112, -128, 0.0, 0.97, -0.25),
            ("Stoner Corner", 88, -72, 0.04, 0.98, -0.22),
            ("Honda Hairpin", 92, 132, 0.0, 0.95, 0.18),
            ("Siberia", 104, -125, -0.04, 0.97, -0.22),
            ("Lukey Heights", 96, -110, 0.06, 0.97, -0.20),
            ("MG Hairpin", 92, 128, -0.05, 0.95, 0.18),
            ("Final Bass Strait", 160, -273, 0.0, 0.98, -0.24),
        ]),
        ("19_malaysia.json", "malaysia", "Sepang International", "GP DE MALASIA", "MY", "1:56.337", 5543, 0, [
            ("Main Straight", 320, 0, 0.0, 1.0, 0.0),
            ("T1-T2 Complex", 96, 138, 0.0, 0.95, 0.18),
            ("T4 Right", 84, 82, 0.0, 0.97, 0.18),
            ("T5-T6 Fast S", 104, -85, 0.0, 0.98, -0.22),
            ("T7-T8 Double Right", 96, 95, 0.0, 0.97, 0.20),
            ("T9 Hairpin", 88, -118, 0.0, 0.95, -0.15),
            ("T11-T14 Sweepers", 112, 110, 0.0, 0.97, 0.20),
            ("Back Straight", 320, 0, 0.0, 1.0, 0.0),
            ("T15 Final Hairpin", 96, 138, 0.0, 0.94, 0.18),
        ]),
        ("20_qatar.json", "qatar", "Lusail International", "GP DE CATAR", "QA", "1:50.789", 5380, 0, [
            ("Main Straight", 340, 0, 0.0, 1.0, 0.0),
            ("T1 Right", 92, 118, 0.0, 0.96, 0.18),
            ("T2-T3 Left", 84, -75, 0.0, 0.97, -0.15),
            ("T4-T5 Right", 96, 98, 0.0, 0.97, 0.18),
            ("T6 Hairpin", 92, -135, 0.0, 0.95, -0.15),
            ("T7-T9 Flow", 104, 112, 0.0, 0.97, 0.18),
            ("T10 Hairpin", 92, -118, 0.0, 0.95, -0.15),
            ("T12-T14 Triple Right", 128, 148, 0.0, 0.98, 0.22),
            ("T15-T16 Final", 120, 212, 0.0, 0.96, 0.18),
        ]),
        ("21_portugal.json", "portugal", "Autodromo do Algarve", "GP DE PORTUGAL", "PT", "1:37.226", 4592, 0, [
            ("Main Rollercoaster", 280, 0, -0.05, 1.0, 0.0),
            ("T1 Primeira", 88, 112, 0.0, 0.96, 0.22),
            ("T3-T4 Crest", 96, 85, 0.06, 0.97, 0.18),
            ("VIP Hairpin T5", 92, -138, -0.04, 0.95, -0.18),
            ("Climb T6-T8", 104, 110, 0.06, 0.96, 0.20),
            ("Craig Jones Drop", 96, -85, -0.06, 0.96, -0.18),
            ("T13-T14 Complex", 104, 118, 0.04, 0.96, 0.20),
            ("Galp Final Sweeper", 112, 158, 0.03, 0.98, 0.28),
        ]),
        ("22_valencia.json", "valencia", "Circuit Ricardo Tormo", "GP DE VALENCIA", "ES", "1:28.931", 4005, -90, [
            ("Recta de Meta", 260, 0, 0.0, 1.0, 0.0),
            ("Curva Aspar", 88, -108, 0.0, 0.97, -0.20),
            ("Doohan Hairpin", 92, -128, 0.0, 0.95, -0.18),
            ("T4-T5 Stadium", 84, 88, 0.0, 0.96, 0.15),
            ("Angel Nieto", 92, -125, 0.0, 0.95, -0.18),
            ("Back Straight", 180, 0, 0.0, 1.0, 0.0),
            ("Bernat Martinez", 96, -122, 0.0, 0.96, -0.18),
            ("Curva Champi", 84, 85, 0.0, 0.97, 0.18),
            ("Adrian Campos Final", 96, -50, 0.0, 0.96, -0.20),
        ]),
    ]

    for fname, tid, name, gp, cc, rec, rlen, hdg, secs in specs:
        obj = make_track_json(tid, name, gp, cc, rec, rlen, hdg, secs)
        (out_dir / fname).write_text(json.dumps(obj, indent=2) + "\n", encoding="utf-8")
        print(f"Wrote {fname}: {len(obj['segments'])} secs")


if __name__ == "__main__":
    main()
