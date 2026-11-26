"""Afet Erken Uyari Istasyonu — devre semasi (net-label stili).
Ayni ada sahip mavi etiketler birbirine baglidir (Proteus'taki LBL gibi)."""
import schemdraw
import schemdraw.elements as elm

schemdraw.config(fontsize=11, lw=1.2)
MAVI = '#1f4e9a'

def net(d, start, text, direction):
    line = getattr(elm.Line().at(start).length(1.4), direction)()
    d += line
    d += elm.Dot(radius=0.07).at(line.end)
    d += elm.Label().at(line.end).label(text, loc=direction, fontsize=10, color=MAVI)

def vcc(d, start, direction):
    l = getattr(elm.Line().at(start).length(1.0), direction)(); d += l
    l2 = elm.Line().at(l.end).up().length(0.4); d += l2
    d += elm.Vdd().at(l2.end).right().label('+5V', fontsize=9)

def gnd(d, start, direction):
    l = getattr(elm.Line().at(start).length(1.0), direction)(); d += l
    l2 = elm.Line().at(l.end).down().length(0.4); d += l2
    d += elm.Ground().at(l2.end).right()

def modul(d, xy, baslik, pinler_ustten, side):
    """pinler_ustten: ustten alta pin adlari."""
    pins = [elm.IcPin(name=p, side=side, anchorname='p_' + p)
            for p in reversed(pinler_ustten)]
    ic = elm.Ic(pins=pins, edgepadH=0.5, pinspacing=1.0, w=3.2, lofst=0.15)
    ic = ic.at(xy).right().label(baslik, 'top', fontsize=11)
    d += ic
    return ic.absanchors

with schemdraw.Drawing(show=False) as d:
    # ---------------- Arduino Uno ----------------
    sol = ['5V', 'A0', 'A1', 'A4/SDA', 'A5/SCL', 'GND']       # ustten alta
    sag = ['D2', 'D3', 'D4', 'D5', 'D6', 'D9', 'D10']
    pins = ([elm.IcPin(name=p, side='left', anchorname='L_' + p.split('/')[0]) for p in reversed(sol)] +
            [elm.IcPin(name=p, side='right', anchorname='R_' + p) for p in reversed(sag)])
    uno = elm.Ic(pins=pins, w=4.2, pinspacing=1.0, edgepadH=0.6, lofst=0.15)
    d += uno.at((0, 0)).right().label('ARDUINO UNO R3', 'top', fontsize=13)
    A = uno.absanchors

    vcc(d, A['L_5V'], 'left')
    net(d, A['L_A0'], 'MQ2_AO', 'left')
    net(d, A['L_A1'], 'ALEV_AO', 'left')
    net(d, A['L_A4'], 'SDA', 'left')
    net(d, A['L_A5'], 'SCL', 'left')
    gnd(d, A['L_GND'], 'left')

    for pin, ad in [('D2', 'PIR_OUT'), ('D3', 'BUTON'), ('D4', 'DHT_DATA'), ('D5', 'LED_R'),
                    ('D6', 'LED_G'), ('D9', 'LED_B'), ('D10', 'BUZZER')]:
        net(d, A['R_' + pin], ad, 'right')

    # ---------------- Sol sutun ----------------
    X1 = -13
    m = modul(d, (X1, 4.5), 'MQ-2 GAZ MODULU', ['VCC', 'AO', 'GND'], 'right')
    vcc(d, m['p_VCC'], 'right'); net(d, m['p_AO'], 'MQ2_AO', 'right'); gnd(d, m['p_GND'], 'right')

    m = modul(d, (X1, -0.5), 'ALEV SENSORU (IR)', ['VCC', 'AO', 'GND'], 'right')
    vcc(d, m['p_VCC'], 'right'); net(d, m['p_AO'], 'ALEV_AO', 'right'); gnd(d, m['p_GND'], 'right')

    m = modul(d, (X1, -6.0), 'LCD 16x2 I2C (adres 0x27)', ['VCC', 'SDA', 'SCL', 'GND'], 'right')
    vcc(d, m['p_VCC'], 'right'); net(d, m['p_SDA'], 'SDA', 'right')
    net(d, m['p_SCL'], 'SCL', 'right'); gnd(d, m['p_GND'], 'right')

    # ---------------- Sag sutun ----------------
    X2 = 13
    m = modul(d, (X2, 4.5), 'PIR HC-SR501', ['VCC', 'OUT', 'GND'], 'left')
    vcc(d, m['p_VCC'], 'left'); net(d, m['p_OUT'], 'PIR_OUT', 'left'); gnd(d, m['p_GND'], 'left')

    m = modul(d, (X2, -0.5), 'DHT11 MODULU', ['+', 'S', '-'], 'left')
    vcc(d, m['p_+'], 'left'); net(d, m['p_S'], 'DHT_DATA', 'left'); gnd(d, m['p_-'], 'left')

    m = modul(d, (X2, -6.0), 'RGB LED MODULU (ortak katot)', ['R', 'G', 'B', '-'], 'left')
    net(d, m['p_R'], 'LED_R', 'left'); net(d, m['p_G'], 'LED_G', 'left')
    net(d, m['p_B'], 'LED_B', 'left'); gnd(d, m['p_-'], 'left')

    # ---------------- Alt: buzzer ve buton ----------------
    y = -11.5
    d += elm.Dot(radius=0.07).at((1.5, y))
    d += elm.Label().at((1.5, y)).label('BUZZER', loc='left', fontsize=10, color=MAVI)
    r = elm.Resistor().at((1.5, y)).right().label('220Ω'); d += r
    sp = elm.Speaker().at(r.end).right().anchor('in1').label('Pasif buzzer', 'right'); d += sp
    l = elm.Line().at(sp.absanchors['in2']).down().length(0.6); d += l
    d += elm.Ground().at(l.end).right()

    d += elm.Dot(radius=0.07).at((-7.5, y))
    d += elm.Label().at((-7.5, y)).label('BUTON', loc='left', fontsize=10, color=MAVI)
    b = elm.Button().at((-7.5, y)).right().label('Susturma butonu (opsiyonel, takili degil)', 'top', fontsize=9); d += b
    l = elm.Line().at(b.end).right().length(0.8); d += l
    l2 = elm.Line().at(l.end).down().length(0.6); d += l2
    d += elm.Ground().at(l2.end).right()

    # ---------------- Baslik blogu ----------------
    d += elm.Label().at((-15.5, -15.5)).label(
        'AFET ERKEN UYARI ISTASYONU  ·  Emirhan  ·  Rev 1.0  ·  26.11.2026\n'
        'Ayni ada sahip mavi etiketler birbirine baglidir. Tum +5V ve GND uclari ortaktir (Arduino 5V / GND).\n'
        'MQ-2 isiticisi ~150 mA ceker; uzun sureli kullanimda breadboard guc modulu onerilir.',
        loc='right', fontsize=10, halign='left')

    d.save('/home/claude/sema/sema.svg')
    d.save('/home/claude/sema/sema.png', dpi=200)
    d.save('/home/claude/sema/sema.pdf')
print('ok')
