# Obudowa centralki v14b (27.11.2026): v13 + wariant B stylu Seeed XIAO ESP32S3 (RAPORT_V14B.md): rowki scian i dachu
# w milimetrach wzorca, otwory zlaczy w plytkich kieszeniach. Bryla, otwory, sruby, wpust, zaczepy, dol, logo jak v13.
# Budowa w ukladzie plytki: X w prawo, Y w dol (od lewego gornego rogu), Z = 0 na wierzchu plytki.
# Na koncu odbicie Y -> 77 - y, zeby STL byl prawdziwym (nie lustrzanym) przedmiotem.
#   uv run --with manifold3d --with numpy python gen_obudowa_v14b.py
import math, json, os
import numpy as np
from manifold3d import Manifold, CrossSection, JoinType

HERE = os.path.dirname(os.path.abspath(__file__))

# ---------- plytka (centralka_v2.kicad_pcb, zamowiona) ----------
PCB_X, PCB_Y, PCB_T = 100.0, 77.0, 1.6
HOLES = [(22.0, 3.5), (97.0, 3.2), (96.5, 73.5)]       # H1-H3, M3
ANT = (69.0, 88.5, 0.0, 7.0)                             # wyciecie pod antena w obrysie plytki

# ---------- obudowa ----------
GAP = 0.5                  # luz plytka-scianka dookola
LINIA = 0.42
WALL = 10 * LINIA          # 4,2: 10 linii (v12 27.11: zapas pod rowki 1,5 mm na dlugich scianach)
R_OUT = 4.0                # promien naroza w rzucie (zewn.); wewn. = R_OUT - WALL
FLOOR, ROOF = 8 * LINIA, 9 * LINIA   # podloga 3,36 (test G: 2,4 mm uginala sie 2 mm pod 100 N)
UNDER, ABOVE = 4.0, 23.5   # pod plytka (koncowki THT), nad plytka do sufitu (zacisk MAX98357A 22,0)

Z_PB = -PCB_T              # spod plytki = linia podzialu
Z_FLOOR_T = Z_PB - UNDER   # -5,6
Z_BOT = Z_FLOOR_T - FLOOR  # -8,0
Z_CEIL = ABOVE             # 23,5
Z_TOP = Z_CEIL + ROOF      # 26,5

IX0, IX1, IY0, IY1 = -GAP, PCB_X + GAP, -GAP, PCB_Y + GAP
OX0, OX1, OY0, OY1 = IX0 - WALL, IX1 + WALL, IY0 - WALL, IY1 + WALL
CX, CY = (OX0 + OX1) / 2, (OY0 + OY1) / 2

# zakladka (wrab): zewnetrzna polowa scianki dolu siega do podzialu, pokrywa wchodzi wewnetrzna polowa w dol
LAP_T = 5 * LINIA          # 2,1: grubosc wpustu pokrywy (wewnetrzna czesc scianki); test A: styk wpustu najbardziej obciazony
LAP_H = 2.5                # wysokosc wpustu ponizej podzialu
LAP_CLR = 0.15             # luz wpustu (na strone)
SNAP_H, SNAP_W, SNAP_L = 0.35, 1.2, 8.0   # zaczep: wypuklosc na wpuscie, wglebienie w scianie dolu
SNAPS_X = [25.0, 75.0]     # na dlugich bokach (przod i tyl), symetrycznie wzgledem srodka plytki? -> wzgledem srodka obudowy

# podpory plytki od podlogi (wolne miejsca na spodzie: wolne_spod.py, odstep od padow THT >= 2,77 mm)
PODPORY = [(x, y) for x in (25.0, 50.0, 75.0) for y in (22.0, 55.0)]   # symetrycznie wzgledem srodka plytki
PODPORA_R = 2.0
# zebra pod dachem (pokrywa): wysokosc i grubosc; omijaja strefy nad wysokimi elementami
ZEBRO_DACH_H, ZEBRO_DACH_T = 3.5, 4 * LINIA
ZEBRA_X = [12.5, 31.25, 50.0, 68.75, 87.5]      # zebra wzdluz Y (symetrycznie wzgledem X 50)
# F1 (RXEF250) stoi pionowo (24.11.2026: zgiety lezal 1 mm nad C1): korpus A 20,8 x E 3,0, wys. B maks. 25,4 nad plytka
# (karta Littelfuse, STOPKI.md) > sufit 23,5 -> kieszen w dachu od spodu, gora obudowy bez zmian
F1_STOI = (14.0, 17.0, 10.6, 31.4, 25.4)          # X0, X1, Y0, Y1, Zmax (os pol X 15,5; pola Y 16 i 26)
KIESZEN_LUZ = 0.6
ZEBRA_Y = [19.25, 38.5, 57.75]                   # zebra wzdluz X (symetrycznie wzgledem Y 38,5)
STREFY_BEZ_ZEBER = [(43.0, 64.4, 34.2, 54.0)]    # nad zaciskiem MAX98357A (22,0 mm; sufit 23,5): zebra nizsze
ZEBRO_OD_SCIANY = -0.5  # zebra wzdluz Y dochodza do dlugich scian (the owner 25.11); tasma J4 przechodzi przez wyciecia TASMA_WYC
TASMA_WYC = (26.0, 57.0, 4.0)   # X od-do (tasma 25,4 nad J4) i glebokosc od sciany: wyciecie dolnej czesci zeber przy przodzie i, lustrzanie, przy tyle
ZEBRO_NAD_MAX = 0.0   # 0,8 sprawdzone 24.11: ugiecie dachu 0,59 przy luzie 0,7 = gorzej niz bez zebra (0,62 przy 1,5)
# polka pod krawedzia plytki
POLKA_W = 1.2              # ile plytki lezy na polce

# sruby: M3 x 30 DIN 912 od gory, wkladka M3 x 5,7 (Ø4,0) w slupku dolu
LEB_D, LEB_H = 6.2, 3.2    # gniazdo lba (leb 5,5 x 3,0)
OTW_SRUBY = 3.4
MEMBRANA = 0.2           # jedna warstwa druku nad otworem sruby (dach na stole), przebic przy montazu
TULEJA_R = 3.25            # tuleja pokrywy przy plytce (strefa bez elementow Ø7)
TULEJA_R_GORA = 4.6        # pogrubienie pod gniazdem lba
Z_TULEJA_GRUBA = 18.0      # od tej wysokosci tuleja gruba (nad modulem ESP32 15,9 i obok)
DOCISK = 0.1               # tuleja konczy sie 0,1 mm ponizej wierzchu plytki (wcisk)
SLUPEK_R = 3.5             # slupek dolu przy plytce (strefa bez miedzi Ø7 na spodzie)
WKL_D, WKL_L = 4.0, 5.7
ZEBRO_T = 2.52             # zebro laczace tuleje / slupek ze scianka (6 linii)
ZEBRO_Z0 = 2.0             # tuleja przy plytce bez zebra do tej wysokosci (D1 1,26 przy H1)

# ---------- otwory (uklad plytki, Z od wierzchu plytki) ----------
J5_Y = [4.0, 9.08, 14.16, 19.24]
J5_OWAL = (3.4, 2.2, 6.8)          # szer. w Y, Z od, Z do
J5_DOSTEP = (3.5, 9.5, 4.0)        # X od, X do, szer. w Y (otwory w dachu na wkretak)
J1_OKNO = (35.5, 54.5, 0.0, 8.0, 1.0)  # Y0, Y1, Z0, Z1, R
J2 = (67.4, 4.4, 11.0, 2.4)        # srodek Y, dl. w Y, srodek Z, wys.
J3 = (27.75, 8.0, 11.0, 2.4)
J6 = (47.75, 8.0, 11.0, 2.4)
USB = (78.73, 15.5, 14.2, 9.5)     # srodek X, szer., srodek Z, wys.; prostokat z R 1,0 jak okno J1 (the owner 24.11); miesci wtyk 14 x 8,5
USB_R = 1.0
J4 = (41.47, 26.5, 21.9, 2.0)      # srodek X, dl., srodek Z, wys.; nad oknem USB, w pasie ozdobnym (tasma wychodzi nad wtykiem 17-20 mm)


def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def rrect(x0, x1, y0, y1, r):
    cs = CrossSection.square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]).translate([x0 + r, y0 + r])
    return cs.offset(r, JoinType.Round, circular_segments=48) if r > 0 else cs


def warstwa(ins, z0, z1):
    """Plyta obrysu zewnetrznego cofnietego o ins, od z0 do z1."""
    r = max(R_OUT - ins, 0.01)
    return Manifold.extrude(rrect(OX0 + ins, OX1 - ins, OY0 + ins, OY1 - ins, r), z1 - z0).translate([0, 0, z0])


def cyl(x, y, z0, z1, r, n=48):
    return Manifold.cylinder(z1 - z0, r, r, n).translate([x, y, z0])


def stadion_poziomy(cx, cz, dl, wys):
    """Profil w plaszczyznie (u, z): stadion o dlugosci dl i wysokosci wys (R = wys/2)."""
    r = wys / 2
    return rrect(cx - dl / 2, cx + dl / 2, cz - r, cz + r, r - 1e-3)


def przez_sciane_x(profil_yz, x0, x1):
    """Profil w (Y, Z) wyciagniety wzdluz X od x0 do x1."""
    m = Manifold.extrude(profil_yz, x1 - x0)          # profil (u=Y, v=Z), wyciagniety wzdluz osi Z
    # obroc tak, by u->Y, v->Z, os wyciagania -> X
    return m.rotate([0, 0, 0]).transform(np.array([[0, 0, 1, x0], [1, 0, 0, 0], [0, 1, 0, 0]], float))


def przez_sciane_y(profil_xz, y0, y1):
    m = Manifold.extrude(profil_xz, y1 - y0)
    return m.transform(np.array([[1, 0, 0, 0], [0, 0, -1, y1], [0, 1, 0, 0]], float))


def zebro_do_sciany(x, y, z0, z1, gr=ZEBRO_T):
    """Zebro od osi otworu do najblizszej scianki (lub dwoch w narozu), gr. gr (pelna szerokosc tulei = wspornik)."""
    m = Manifold()
    d = {"L": x - IX0, "R": IX1 - x, "T": y - IY0, "B": IY1 - y}
    for k, v in d.items():
        if v > 6.0:
            continue
        t = gr / 2
        if k == "L": m += box(OX0 + 1, x, y - t, y + t, z0, z1)
        if k == "R": m += box(x, OX1 - 1, y - t, y + t, z0, z1)
        if k == "T": m += box(x - t, x + t, OY0 + 1, y, z0, z1)
        if k == "B": m += box(x - t, x + t, y, OY1 - 1, z0, z1)
    return m


# ================= DOL =================
def dol():
    b = warstwa(0, Z_BOT, Z_PB)                              # pelny blok do podzialu
    b -= Manifold.extrude(rrect(IX0, IX1, IY0, IY1, max(R_OUT - WALL, 0.3)), Z_PB - Z_FLOOR_T + 1).translate([0, 0, Z_FLOOR_T])
    # wrab na wpust pokrywy: zdejmij wewnetrzna czesc scianki (LAP_T + luz) na wysokosci LAP_H + luz
    ins = WALL - LAP_T - LAP_CLR
    b -= (warstwa(ins, Z_PB - LAP_H - 0.2, Z_PB + 1) - warstwa(WALL + 0.01, Z_PB - LAP_H - 1, Z_PB + 2))
    # polka pod krawedzia plytki (od podlogi, polaczona z podloga i dolna czescia scianki)
    obw = Manifold.extrude(rrect(IX0 + 0.2 + LAP_CLR, IX1 - 0.2 - LAP_CLR, IY0 + 0.2 + LAP_CLR, IY1 - 0.2 - LAP_CLR, 0.5), Z_PB - Z_FLOOR_T).translate([0, 0, Z_FLOOR_T])
    wew = Manifold.extrude(rrect(POLKA_W, PCB_X - POLKA_W, POLKA_W, PCB_Y - POLKA_W, 0.5), Z_PB - Z_FLOOR_T + 1).translate([0, 0, Z_FLOOR_T - 0.5])
    b += obw - wew
    # polka zlaczona ze scianka ponizej wpustu pokrywy
    b += Manifold.extrude(rrect(IX0 - 0.5, IX1 + 0.5, IY0 - 0.5, IY1 + 0.5, 0.5), Z_PB - LAP_H - 0.3 - Z_FLOOR_T).translate([0, 0, Z_FLOOR_T]) - wew
    b -= box(ANT[0] + 1.0, ANT[1] - 1.0, IY0 + 0.6, ANT[3] - POLKA_W, Z_FLOOR_T + 0.01, Z_PB + 1)   # pod antena plytki nie ma
    for x, y in PODPORY:
        b += cyl(x, y, Z_FLOOR_T - 0.1, Z_PB, PODPORA_R)
    # slupki: przy plytce Ø7, zebro do scianki, wkladka
    for x, y in HOLES:
        b += cyl(x, y, Z_FLOOR_T - 0.1, Z_PB, SLUPEK_R)
        b += zebro_do_sciany(x, y, Z_FLOOR_T - 0.1, Z_PB)
    for x, y in HOLES:
        b -= cyl(x, y, Z_PB - WKL_L - 0.1, Z_PB + 1, WKL_D / 2)
        b -= cyl(x, y, Z_PB - WKL_L - 0.4, Z_PB - WKL_L, 1.25)
    # miejsce na wpust pokrywy (z luzem) wycina zebra, slupki i polke
    b -= warstwa(WALL - LAP_T - LAP_CLR, Z_PB - LAP_H - 0.2, Z_PB + 1) - warstwa(WALL + LAP_CLR, Z_PB - LAP_H - 1, Z_PB + 2)
    # zaczepy: wglebienie w zewnetrznej czesci scianki (od strony wrebu)
    for sx in SNAPS_X:
        for yy, s in ((OY0 + WALL - LAP_T - LAP_CLR, -1), (OY1 - WALL + LAP_T + LAP_CLR, 1)):
            b -= box(sx - SNAP_L / 2 - 0.3, sx + SNAP_L / 2 + 0.3, yy - (0.45 if s < 0 else 0.2), yy + (0.45 if s > 0 else 0.2),
                     Z_PB - LAP_H + 0.4, Z_PB - LAP_H + 0.4 + SNAP_W + 0.3)
    return b


# ================= POKRYWA =================
def pokrywa():
    c = warstwa(0, Z_PB, Z_TOP)
    c -= Manifold.extrude(rrect(IX0, IX1, IY0, IY1, max(R_OUT - WALL, 0.3)), Z_CEIL - Z_PB + 1).translate([0, 0, Z_PB - 0.5])
    # wpust w dol (wewnetrzna czesc scianki)
    ins = WALL - LAP_T
    c += warstwa(ins, Z_PB - LAP_H, Z_PB + 0.01) - warstwa(WALL, Z_PB - LAP_H - 1, Z_PB + 1)
    # zaczepy: wypuklosc na zewnetrznej stronie wpustu
    for sx in SNAPS_X:
        for yy, s in ((OY0 + ins, -1), (OY1 - ins, 1)):
            y0, y1 = (yy - SNAP_H, yy + 0.2) if s < 0 else (yy - 0.2, yy + SNAP_H)
            c += box(sx - SNAP_L / 2, sx + SNAP_L / 2, y0, y1, Z_PB - LAP_H + 0.55, Z_PB - LAP_H + 0.55 + SNAP_W)
    # zebra pod dachem (siatka, od sufitu w dol)
    zb = Manifold()
    for x in ZEBRA_X:
        zb += box(x - ZEBRO_DACH_T / 2, x + ZEBRO_DACH_T / 2, IY0 + ZEBRO_OD_SCIANY, IY1 - ZEBRO_OD_SCIANY, Z_CEIL - ZEBRO_DACH_H, Z_CEIL + 0.5)
    for y in ZEBRA_Y:
        zb += box(IX0 - 0.5, IX1 + 0.5, y - ZEBRO_DACH_T / 2, y + ZEBRO_DACH_T / 2, Z_CEIL - ZEBRO_DACH_H, Z_CEIL + 0.5)
    tx0, tx1, td = TASMA_WYC     # przejscie tasmy J4 pod zebrami (przy przodzie; przy tyle lustrzanie dla symetrii)
    for ya, yb in ((IY1 - td, IY1 + 1), (IY0 - 1, IY0 + td)):
        zb -= box(tx0, tx1, ya, yb, Z_CEIL - ZEBRO_DACH_H - 1, J4[2] + J4[3] / 2 + 0.3)
    for x0, x1, y0, y1 in STREFY_BEZ_ZEBER:
        zb -= box(x0, x1, y0, y1, Z_CEIL - ZEBRO_DACH_H - 1, Z_CEIL - max(ZEBRO_NAD_MAX, 0.01))   # nad MAX bez zeber
    c += zb
    # tuleje dociskowe z zebrami do scianek
    for x, y in HOLES:
        t = cyl(x, y, -DOCISK, Z_CEIL + 0.5, TULEJA_R)
        t += cyl(x, y, Z_TULEJA_GRUBA, Z_CEIL + 0.5, TULEJA_R_GORA)
        t += zebro_do_sciany(x, y, -DOCISK, Z_CEIL + 0.5, 2 * TULEJA_R)
        t += zebro_do_sciany(x, y, Z_TULEJA_GRUBA, Z_CEIL + 0.5, 2 * TULEJA_R_GORA)
        c += t
    for x, y in HOLES:
        c -= cyl(x, y, -1, Z_TOP - LEB_H - MEMBRANA, OTW_SRUBY / 2)   # membrana 0,2 nad otworem: druk bez podpor, przebic sruba
        c -= cyl(x, y, Z_TOP - LEB_H, Z_TOP + 1, LEB_D / 2)
    # --- otwory lewa scianka (X ujemne) ---
    xl0, xl1 = OX0 - 1, IX0 + 0.6
    for y in J5_Y:
        w, z0, z1 = J5_OWAL
        prof = rrect(y - w / 2, y + w / 2, z0, z1, w / 2 - 1e-3)
        c -= przez_sciane_x(prof, xl0, xl1)
    y0, y1, z0, z1, r = J1_OKNO
    c -= przez_sciane_x(rrect(y0, y1, z0, z1, r), xl0, xl1)
    yc, dl, zc, h = J2
    c -= przez_sciane_x(stadion_poziomy(yc, zc, dl, h), xl0, xl1)
    # --- prawa ---
    xr0, xr1 = IX1 - 0.6, OX1 + 1
    for yc, dl, zc, h in (J3, J6):
        c -= przez_sciane_x(stadion_poziomy(yc, zc, dl, h), xr0, xr1)
    # --- przod (Y = 77) ---
    yf0, yf1 = IY1 - 0.6, OY1 + 1
    xc, w, zc, h = USB
    c -= przez_sciane_y(rrect(xc - w / 2, xc + w / 2, zc - h / 2, zc + h / 2, USB_R), yf0, yf1)
    xc, dl, zc, h = J4
    c -= przez_sciane_y(stadion_poziomy(xc, zc, dl, h), yf0, yf1)
    c = wyglad(c)
    c = znak_dach(c)
    # napis na scianach usuniety (the owner 25.11)
    x0, x1, y0, y1, zt = F1_STOI
    c -= box(x0 - KIESZEN_LUZ, x1 + KIESZEN_LUZ, y0 - KIESZEN_LUZ, y1 + KIESZEN_LUZ, Z_CEIL - ZEBRO_DACH_H - 1, zt + KIESZEN_LUZ)
    # --- dach: dostep do srub J5 ---
    xa0, xa1, wa = J5_DOSTEP
    for y in J5_Y:
        c -= Manifold.extrude(rrect(xa0, xa1, y - wa / 2, y + wa / 2, wa / 2 - 1e-3), ROOF + 2).translate([0, 0, Z_CEIL - 1])
    return c


FAZA_DACH_W, FAZA_DACH_KAT = 0.8, 70.0   # faza krawedzi dachu (druk dachem do stolu: >= 70 st.)
TAB = (36.0, 64.0, 25.0, 52.0, 3.0)      # tabliczka z logo na dachu: X0, X1, Y0, Y1, R
TAB_ROWEK = (0.8, 0.6)                   # rowek obrysu tabliczki: szer., gl.

# ================= WYGLAD v14b (27.11.2026): wariant B kopii stylu Seeed XIAO ESP32S3 =================
# Pomiary wzorca (STL z Pobranych, RAPORT_V14B.md): rowek sciany szer. 2,0 na licu, dno 1,0, gl. 0,5 (boki 45 st.
# w rzucie), rozstaw 6,0, rowki przez cala wysokosc sciany; otwor zlacza w plytkiej kieszeni gl. 0,5, obrys otworu
# + 2,0; wieczko: rowki wzdluz dluzszego boku szer. 2,7, gl. 0,4, rozstaw 4,8, konce zaokraglone, 3,3 od konca.
RB_W, RB_DNO, RB_D, RB_P = 2.0, 1.0, 0.5, 6.0     # rowek sciany: szer. na licu, szer. dna, glebokosc, rozstaw
KIESZ_OFF, KIESZ_D = 2.0, 0.5                     # kieszen wokol otworu: odsuniecie obrysu, glebokosc
KIESZ_KAT = 72.0                                  # dolna krawedz kieszeni (w uzyciu) skosem od poziomu: druk dachem do stolu
RD_W, RD_D, RD_P = 2.7, 0.4, 4.8                  # rowek dachu: szer. na licu, gl., rozstaw (wzorzec)
RD_KAT = 70.0                                     # boki rowka dachu (wzorzec 45 st. -> w druku nawis; 70 st., dno 2,41 = most <= 2,5)
RD_KONIEC = 3.3                                   # koniec rowka od krawedzi dachu (wzorzec 3,3)
RD_MARG = 1.2                                     # odstep rowka dachu od gniazd lbow, dostepu J5, kieszeni F1, tabliczki
WENT_X = (18.0, 82.0)                             # v15: zakres X szczelin przelotowych w rowkach dachu (symetrycznie)
WENT_SZ = 1.6                                     # szerokosc szczeliny przelotowej (w dnie rowka 2,41)
RD_MIN = 6.0                                      # krotsze odcinki osi rowka nie powstaja
UKLAD = {}


def _prisma_xy(pts, z0, z1):
    cs = CrossSection([pts])
    if cs.area() <= 0:
        cs = CrossSection([pts[::-1]])
    return Manifold.extrude(cs, z1 - z0).translate([0, 0, z0])


def rowki_scian():
    """v15b (the owner 27.11: zabki symetrycznie w otworach): rozstaw rowkow dobrany osobno dla kazdej sciany tak, by srodek
    kazdego otworu wypadal na osi rowka albo na srodku zebra (wtedy rowki przechodza przez przejscie przy otworze
    symetrycznie). Przod i tyl ten sam raster (te same X). Profil rowka jak wzorzec: 2,0 na licu, dno 1,0, gl. 0,5."""
    m = Manifold()
    z0, z1 = Z_PB - 1.0, Z_TOP + 1.0
    a, b = RB_W / 2 + 1.0, RB_DNO / 2
    sciany = {
        "przod": (RASTER["przod"], OX0 + R_OUT, OX1 - R_OUT),
        "tyl":   (RASTER["przod"], OX0 + R_OUT, OX1 - R_OUT),
        "lewa":  (RASTER["lewa"], OY0 + R_OUT, OY1 - R_OUT),
        "prawa": (RASTER["prawa"], OY0 + R_OUT, OY1 - R_OUT),
    }
    for sc, ((kotw, p, s0), lo, hi) in sciany.items():
        # osie rowkow: kotw + (k + s0) * p, w obrebie plaskiej czesci sciany z zapasem
        kmin = math.ceil((lo + RB_W / 2 + 0.5 - kotw) / p - s0)
        kmax = math.floor((hi - RB_W / 2 - 0.5 - kotw) / p - s0)
        osie = [kotw + (k + s0) * p for k in range(kmin, kmax + 1)]
        UKLAD[sc] = dict(rozstaw=round(p, 4), n=len(osie), pierwszy_od_naroza=round(osie[0] - lo, 2), ostatni_od_naroza=round(hi - osie[-1], 2))
        for u in osie:
            if sc == "przod":
                m += _prisma_xy([(u - a, OY1 + 1), (u + a, OY1 + 1), (u + b, OY1 - RB_D), (u - b, OY1 - RB_D)], z0, z1)
            elif sc == "tyl":
                m += _prisma_xy([(u - a, OY0 - 1), (u + a, OY0 - 1), (u + b, OY0 + RB_D), (u - b, OY0 + RB_D)], z0, z1)
            elif sc == "lewa":
                m += _prisma_xy([(OX0 - 1, u - a), (OX0 - 1, u + a), (OX0 + RB_D, u + b), (OX0 + RB_D, u - b)], z0, z1)
            else:
                m += _prisma_xy([(OX1 + 1, u - a), (OX1 + 1, u + a), (OX1 - RB_D, u + b), (OX1 - RB_D, u - b)], z0, z1)
    return m


# Raster rowkow: (kotwica = srodek otworu, rozstaw, przesuniecie 0 = rowek na srodku otworu / 0,5 = zebro na srodku).
# Rozstaw z warunku: odleglosci miedzy srodkami otworow sciany = calkowita wielokrotnosc pol rozstawu.
#  przod/tyl: USB 78,73 i J4 41,47 -> 37,26 = 12 x 3,105 -> rozstaw 6,21 (dokladnie)
#  lewa: J1 45,0, J5 11,62, J2 67,4 -> 33,38 i 22,4 = 12 i 8 polowek -> rozstaw 5,575 (blad <= 0,1 mm)
#  prawa: J3 27,75 i J6 47,75 -> 20,0 = 7 x 2,857 -> rozstaw 5,714 (dokladnie)
RASTER = {"przod": (78.73, 6.21, 0.5),
          "lewa": (45.0, 2 * (33.38 * 12 + 22.4 * 8) / (12 ** 2 + 8 ** 2), 0.0),
          "prawa": (27.75, 40.0 / 7.0, 0.5)}


def _plaster(sc, p, w):
    if sc == "lewa":  return przez_sciane_x(p, OX0 + w - 0.005, OX0 + w + 0.005)
    if sc == "prawa": return przez_sciane_x(p, OX1 - w - 0.005, OX1 - w + 0.005)
    if sc == "przod": return przez_sciane_y(p, OY1 - w - 0.005, OY1 - w + 0.005)
    return przez_sciane_y(p, OY0 + w - 0.005, OY0 + w + 0.005)


def _lejek(sc, prof):
    """v15 (the owner 27.11: otwory nie jak zwykle wyciecie): lagodne przejscie wokol otworu. Na licu obrys otworu
    powiekszony o PRZ_B, w glebokosci PRZ_T dokladnie obrys otworu; skos PRZ_KAT od lica (= od poziomu na dolnej
    krawedzi), wiec w druku dachem do stolu dolna krawedz nie jest nawisem. Jednakowy dookola."""
    run = PRZ_B / PRZ_T                                   # przesuniecie obrysu na 1 mm glebokosci
    zew = _plaster(sc, prof.offset(PRZ_B + run * 1.0, JoinType.Round, circular_segments=48), -1.0)
    wew = _plaster(sc, prof, PRZ_T)
    return Manifold.hull(zew + wew)


def kieszenie_zlaczy():
    """Kazdy otwor (grupa J5 jako jedna calosc) w lagodnym przejsciu _lejek()."""
    m = Manifold()
    lst = []
    w, z0, z1 = J5_OWAL                                   # J5: 4 owale w jednym wspolnym przejsciu (stadion wokol grupy)
    lst.append(("lewa", rrect(J5_Y[0] - w / 2, J5_Y[-1] + w / 2, z0, z1, w / 2 - 1e-3)))
    y0, y1, z0, z1, r = J1_OKNO
    lst.append(("lewa", rrect(y0, y1, z0, z1, r)))
    yc, dl, zc, h = J2
    lst.append(("lewa", stadion_poziomy(yc, zc, dl, h)))
    for yc, dl, zc, h in (J3, J6):
        lst.append(("prawa", stadion_poziomy(yc, zc, dl, h)))
    xc, w, zc, h = USB
    lst.append(("przod", rrect(xc - w / 2, xc + w / 2, zc - h / 2, zc + h / 2, USB_R)))
    xc, dl, zc, h = J4
    lst.append(("przod", stadion_poziomy(xc, zc, dl, h)))
    for sc, p in lst:
        m += _lejek(sc, p)
    return m


PRZ_T = 0.8                                       # glebokosc przejscia przy otworze
PRZ_KAT = 72.0                                    # skos przejscia od lica (>= 70 st. wymog druku)
PRZ_B = PRZ_T * math.tan(math.radians(PRZ_KAT))   # szerokosc przejscia na licu (2,46 mm)


def rowki_dachu():
    """Rowki wzdluz X na dachu (jak wieczko wzorca): rozstaw RD_P, pole symetryczne wzgledem Y 38,5 z gladkim pasem
    na osi (jak wzorzec). Rowek przerwany (konce zaokraglone) przy tabliczce, gniazdach lbow, dostepie J5 i kieszeni F1."""
    m = Manifold()
    r_l = RD_W / 2
    r_d = r_l - RD_D / math.tan(math.radians(RD_KAT))
    xa, xb = OX0 + RD_KONIEC + r_l, OX1 - RD_KONIEC - r_l          # zakres osi rowka
    ys, k = [], 0
    while 38.5 + RD_P / 2 + k * RD_P + r_l <= OY1 - 5.0:
        ys += [38.5 - RD_P / 2 - k * RD_P, 38.5 + RD_P / 2 + k * RD_P]; k += 1
    x0, x1, y0, y1, _ = TAB
    f = F1_STOI
    prost = [(x0, x1, y0, y1)]
    prost += [(f[0] - KIESZEN_LUZ, f[1] + KIESZEN_LUZ, f[2] - KIESZEN_LUZ, f[3] + KIESZEN_LUZ)]
    xa0, xa1, wa = J5_DOSTEP
    prost += [(xa0, xa1, y - wa / 2, y + wa / 2) for y in J5_Y]
    kola = [(x, y, LEB_D / 2) for x, y in HOLES]
    # v15: przeszkody odbite wzgledem X 50 i Y 38,5 -> przerwy rowkow symetryczne w obu osiach
    prost = [q for (a, b, c, d) in prost for q in ((a, b, c, d), (100.0 - b, 100.0 - a, c, d), (a, b, 77.0 - d, 77.0 - c), (100.0 - b, 100.0 - a, 77.0 - d, 77.0 - c))]
    kola = [q for (x, y, r) in kola for q in ((x, y, r), (100.0 - x, y, r), (x, 77.0 - y, r), (100.0 - x, 77.0 - y, r))]
    odc_all = []
    for yg in sorted(ys):
        blok = []
        for (a, b, c, d) in prost:
            if yg + r_l + RD_MARG > c and yg - r_l - RD_MARG < d:
                blok.append((a - RD_MARG - r_l, b + RD_MARG + r_l))
        for (cx, cy, r) in kola:
            R = r + RD_MARG + r_l
            if abs(yg - cy) < R:
                hw = math.sqrt(R * R - (yg - cy) ** 2)
                blok.append((cx - hw, cx + hw))
        odc, x = [], xa
        for (a, b) in sorted(blok):
            if a > x: odc.append((x, min(a, xb)))
            x = max(x, b)
        if x < xb: odc.append((x, xb))
        for (a, b) in odc:
            if b - a < RD_MIN:
                continue
            odc_all.append((round(yg, 2), round(a - r_l, 2), round(b + r_l, 2)))
            gora = Manifold.extrude(rrect(a - r_l, b + r_l, yg - r_l, yg + r_l, r_l - 1e-3), 1.0).translate([0, 0, Z_TOP])
            dno = Manifold.extrude(rrect(a - r_d, b + r_d, yg - r_d, yg + r_d, r_d - 1e-3), 0.01).translate([0, 0, Z_TOP - RD_D])
            m += Manifold.hull(gora + dno)
            sa, sb = max(a, WENT_X[0]), min(b, WENT_X[1])
            k_od_osi = int(round((abs(yg - 38.5) - RD_P / 2) / RD_P))
            if sb - sa >= RD_MIN and k_od_osi % 2 == 0:   # v15: szczelina na wylot co drugi rowek, symetrycznie (wentylacja; dach sztywniejszy)
                m += Manifold.extrude(rrect(sa, sb, yg - WENT_SZ / 2, yg + WENT_SZ / 2, WENT_SZ / 2 - 1e-3), ROOF + 2).translate([0, 0, Z_CEIL - 1])
    UKLAD["dach"] = dict(n_linii=len(ys), odcinki=len(odc_all), szer_dna=round(2 * r_d, 2))
    UKLAD["dach_odcinki"] = odc_all
    return m


def wyglad(c):
    c -= rowki_scian()
    c -= kieszenie_zlaczy()
    c -= rowki_dachu()
    # tabliczka z logo: obrys rowkiem (jak v13)
    x0, x1, ty0, ty1, r = TAB
    sz_, gl = TAB_ROWEK
    ob = Manifold.extrude(rrect(x0, x1, ty0, ty1, r), gl + 1).translate([0, 0, Z_TOP - gl]) - \
         Manifold.extrude(rrect(x0 + sz_, x1 - sz_, ty0 + sz_, ty1 - sz_, r - sz_), gl + 2).translate([0, 0, Z_TOP - gl - 1])
    c -= ob
    # faza krawedzi dachu (jak v13: 0,8 mm pod 70 st.; wzorzec 2,0 pod 45 st. = w druku dachem do stolu nawis)
    h = FAZA_DACH_W * math.tan(math.radians(FAZA_DACH_KAT))
    zf = Z_TOP - h
    ostry = warstwa(0.0, zf, Z_TOP + 1)
    sciete = Manifold.hull(warstwa(0.0, zf, zf + 0.01) + warstwa(FAZA_DACH_W, Z_TOP - 0.01, Z_TOP))
    c -= ostry - sciete - warstwa(FAZA_DACH_W + 0.01, zf - 1, Z_TOP + 2)
    return c


# ================= ZNAK ESPCanBox (branding/final, autor grabowski98, CC BY 4.0) =================
# Ikona I4 = kostka zlacza 2 x N z zatrzaskiem (funkcja cube() przepisana z branding/final/make_final.py),
# na dachu w srodkowym rombie: piny na wylot, obrys rowkiem 1 kropki gl. ZNAK_GL. Napis ESPCanBox krojem 5x7
# (HD44780, jak w logo) na przedniej i tylnej scianie miedzy wnekami: 3 wiersze ESP / Can / Box, "Can" w odwroconym bloku.
def cube(G, n, h, mg, wall, wall_v, latch_w, latch_h, p=3, w=1):
    g = [["."] * G for _ in range(G)]
    s2 = G - (n - 1) * p - w
    xs = [s2 // 2 + i * p for i in range(n)]
    x0 = xs[0] - wall; x1 = G - 1 - x0
    hh = wall_v + h + mg + h + wall_v
    total = latch_h + hh
    y0 = (G - total) // 2
    lx0 = (G - latch_w) // 2
    hy0, hy1 = y0 + latch_h, y0 + latch_h + hh - 1
    for yy in range(y0, hy0):
        for xx in range(lx0, lx0 + latch_w): g[yy][xx] = "K"
    for yy in range(hy0, hy1 + 1):
        for xx in range(x0, x1 + 1): g[yy][xx] = "K"
    for yy, xx in ((hy0, x0), (hy0, x1), (hy1, x0), (hy1, x1)):
        g[yy][xx] = "."
    for py in (hy0 + wall_v, hy0 + wall_v + h + mg):
        for px_ in xs:
            for yy in range(py, py + h):
                for xx in range(px_, px_ + w): g[yy][xx] = "o"
    return ["".join(r) for r in g]

GL = {'E': ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
      'S': [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
      'P': ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
      'C': [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
      'a': [".....", ".....", ".###.", "....#", ".####", "#...#", ".####"],
      'n': [".....", ".....", "#.##.", "##..#", "#...#", "#...#", "#...#"],
      'B': ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
      'o': [".....", ".....", ".###.", "#...#", "#...#", "#...#", ".###."],
      'x': [".....", ".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#"]}
ZNAK_IKONA = cube(32, 8, 3, 3, 3, 3, 8, 3)        # ICON32 z make_final.py: zlacze 2 x 8 (jak J1)
ZNAK_PX = 0.8                                     # kropka ikony na dachu [mm]
ZNAK_GL = 0.6                                     # grubosc wkladki logo (3 warstwy po 0,2) i glebokosc grawerunku napisu
NAPIS_PX = 0.70                                   # kropka napisu na scianie [mm]
NAPIS_ZC = 9.9                                    # srodek napisu w Z: miedzy szwem (-1,6) a pasem ozdobnym (20,9)


def ikona_cells():
    ink = {(x, y) for y, r in enumerate(ZNAK_IKONA) for x, ch in enumerate(r) if ch != "."}
    piny = {(x, y) for y, r in enumerate(ZNAK_IKONA) for x, ch in enumerate(r) if ch == "o"}
    xs = [q[0] for q in ink]; ys = [q[1] for q in ink]
    return ink, piny, (min(xs), max(xs), min(ys), max(ys))


def romb_srodek_bok():
    """Bok pelnego rombu, w ktorym miesci sie ikona z zapasem 2,5 mm."""
    ink, piny, (x0, x1, y0, y1) = ikona_cells()
    w, h = (x1 - x0 + 3) * ZNAK_PX, (y1 - y0 + 3) * ZNAK_PX
    return ((w + h) / 2 + 2.5) * math.sqrt(2)


def logo_wkladka():
    """Ikona ESPCanBox jako pelna wkladka w dachu do druku drugim kolorem (the owner 25.11: logo biale, obudowa czarna).
    Korpus i zatrzask ikony (K) = wkladka gr. ZNAK_GL od lica dachu; piny (o) zostaja w kolorze obudowy.
    Pokrywa drukuje sie dachem do stolu, wiec kolor zmienia sie tylko w pierwszych warstwach."""
    ink, piny, (x0, x1, y0, y1) = ikona_cells()
    cx, cy = (x0 + x1 + 1) / 2, (y0 + y1 + 1) / 2
    m = Manifold()
    for (x, y) in ink - piny:
        m += box(50.0 + (x - cx) * ZNAK_PX, 50.0 + (x - cx + 1) * ZNAK_PX, 38.5 + (y - cy) * ZNAK_PX, 38.5 + (y - cy + 1) * ZNAK_PX,
                 Z_TOP - ZNAK_GL, Z_TOP)
    return m


def znak_dach(c):
    return c - logo_wkladka()


def napis_sciana(c):
    wiersze = ["ESP", "Can", "Box"]
    def wiersz(t):
        cells = set(); x = 0
        for i, ch in enumerate(t):
            for yy, r in enumerate(GL[ch]):
                for xx, v in enumerate(r):
                    if v == "#": cells.add((x + xx, yy))
            x += 6
        return cells, x - 1
    lines = [wiersz(t) for t in wiersze]
    W = max(w for _, w in lines)
    H = 7 * 3 + 2 * 3                                   # 3 wiersze po 7, odstep 3 kropki (blok Can ma zapas 1)
    zc = NAPIS_ZC
    m = Manifold()
    for li, (cells, w) in enumerate(lines):
        off = (W - w) / 2
        yrow = li * 10
        if wiersze[li] == "Can":   # odwrocony blok: graweruj tlo bloku, litery zostaja
            blok = {(x, y) for x in range(-1, w + 1) for y in range(-1, 8)}
            cells = blok - cells
        for (x, y) in cells:
            u0 = (x + off - W / 2) * NAPIS_PX; u1 = u0 + NAPIS_PX
            z1 = zc + (H / 2 - (yrow + y)) * NAPIS_PX; z0 = z1 - NAPIS_PX
            m += box(50.0 + u0, 50.0 + u1, -10, 0, z0, z1)
    przod = m.translate([0, OY1 + 10 - ZNAK_GL, 0])          # rowki gl. ZNAK_GL od lica przedniej sciany
    tyl = przod.mirror([0, 1, 0]).translate([0, OY0 + OY1, 0]).mirror([1, 0, 0]).translate([100.0, 0, 0])   # czytelny od tylu
    c -= przod + tyl
    return c


def odbij(m):
    """Uklad plytki (Y w dol) -> prawdziwy przedmiot (Y w gore): y' = PCB_Y - y."""
    return m.mirror([0, 1, 0]).translate([0, PCB_Y, 0])


def write_stl(m, path, name):
    mesh = m.to_mesh()
    v = np.asarray(mesh.vert_properties)[:, :3]
    t = np.asarray(mesh.tri_verts)
    with open(path, "w") as f:
        f.write(f"solid {name}\n")
        for a, b_, c_ in t:
            p0, p1, p2 = v[a], v[b_], v[c_]
            n = np.cross(p1 - p0, p2 - p0); ln = np.linalg.norm(n); n = n / ln if ln else n
            f.write(f" facet normal {n[0]:.5f} {n[1]:.5f} {n[2]:.5f}\n  outer loop\n")
            for p in (p0, p1, p2):
                f.write(f"   vertex {p[0]:.4f} {p[1]:.4f} {p[2]:.4f}\n")
            f.write("  endloop\n endfacet\n")
        f.write(f"endsolid {name}\n")


DOL, GORA = dol(), pokrywa()
LOGO = logo_wkladka()

if __name__ == "__main__":
    b, c = odbij(DOL), odbij(GORA)
    write_stl(b, os.path.join(HERE, "enclosure_bottom.stl"), "centralka v14b dol")
    # pokrywa do druku: dachem do stolu (obrot 180 st. wokol X), Z od 0
    cp = c.rotate([180, 0, 0]); bb = cp.bounding_box(); cp = cp.translate([0, 0, -bb[2]])
    lp = odbij(LOGO).rotate([180, 0, 0]).translate([0, 0, -bb[2]])     # to samo przesuniecie co pokrywa
    write_stl(cp, os.path.join(HERE, "enclosure_top.stl"), "centralka v14b gora (dachem do stolu)")
    write_stl(lp, os.path.join(HERE, "enclosure_top_logo_inlay.stl"), "centralka v14b logo (wkladka, drugi kolor)")
    print(f"logo: {LOGO.volume():.1f} mm3, kolizja z pokrywa {(GORA ^ LOGO).volume():.3f} mm3, Z druku {lp.bounding_box()[2]:.2f}..{lp.bounding_box()[5]:.2f}")
    bb = (b + c).bounding_box()
    print(f"v15: zewnatrz {bb[3]-bb[0]:.2f} x {bb[4]-bb[1]:.2f} x {bb[5]-bb[2]:.2f} mm; bryl dol {len(b.decompose())}, gora {len(c.decompose())}")
    print(f"kolizja dol-gora: {(b ^ c).volume():.3f} mm3")
    pcb = box(0, PCB_X, 0, PCB_Y, Z_PB, 0) - box(ANT[0], ANT[1], -1, ANT[3], Z_PB - 1, 1)
    print(f"kolizja plytka-dol {(DOL ^ pcb).volume():.3f}, plytka-gora {(GORA ^ pcb).volume():.3f} mm3 (gora: docisk tulei {DOCISK} mm)")
    leb_top = Z_TOP - LEB_H + 3.0
    print(f"sruba M3x30: leb {Z_TOP-LEB_H:.1f}..{leb_top:.1f} (dach {Z_TOP}), koniec {Z_TOP-LEB_H-30:.1f}, wkrecenie {Z_PB-(Z_TOP-LEB_H-30):.1f} mm, dno wkladki {Z_PB-WKL_L:.1f}")
