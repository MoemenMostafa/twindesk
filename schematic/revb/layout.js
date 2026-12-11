// Placement on the A4 sheet (1170 x 825 units of 10 mil, y up, title block bottom-right). [x, y, rotation]
const L = {}, T = [];
const at = (ref, x, y, r = 0) => (L[ref] = [x, y, r]);
const title = (text, x, y) => T.push([text, x, y]);

title('POWER: all from PC 1 USB (RP2040-A 5V pin)', 40, 790);
at('U7', 200, 710); at('C20', 90, 650, 270); at('C21', 310, 650, 270);

title('USB-A HOST PORTS (PIO-USB, 500 mA resettable fuse)', 430, 790);
at('F1', 500, 735); at('C24', 590, 670, 270); at('J4', 720, 720); at('J5', 920, 720);

title('RP2040-A (RP2040-Zero module): USB device to PC 1', 40, 560);
at('A1', 300, 410);

title('ESP32 (Bluetooth host). UART0 = link + flashing port', 520, 560);
at('U1', 640, 400); at('R20', 800, 500, 90); at('C43', 850, 500, 270); at('C44', 900, 500, 270); at('C45', 950, 500, 270);

title('BUTTONS AND LEDS', 40, 260);
at('SW1', 90, 210); at('SW2', 90, 130); at('R22', 230, 210); at('LED1', 390, 210, 180); at('R23', 230, 150); at('LED2', 390, 150, 180);

title('ISOLATOR (only link to side B)', 450, 260);
at('U6', 560, 170); at('C46', 470, 100, 270); at('C47', 650, 100, 270);

title('RP2040-B (RP2040-Zero): PC 2 only, GND_B', 820, 415);
at('A2', 1050, 255);

title('USB-A PROTECTION: ESD at the socket, 22 ohm series at RP2040-A', 1130, 790);
at('U8', 1200, 720); at('U9', 1200, 610); at('R24', 1400, 740); at('R25', 1400, 700); at('R26', 1400, 640); at('R27', 1400, 600);

module.exports = { L, T };
