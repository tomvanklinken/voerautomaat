# Originele print van de visautomaat

Archief van de print die met de vijvervoerautomaat werd geleverd, zodat de automaat terug te bouwen is
naar de fabrieksstaat. Foto en aansluitingen zijn op 2026-12-11 vastgelegd, vóór de print werd
vervangen door het eigen bord (`docs/bringup-log-vis.md`).

![Onderkant van de originele print, met de aangesoldeerde draden](print-onderkant.jpg)

Op de print zit een sticker met `34?/0322`; het derde cijfer is overschreven. De opdruk naast de
sensordraden is `TX+`, `RX+` en `COM−`.

## Aansluitingen

Alle draden zijn op de print gesoldeerd. Terugzetten: de draden weer op dezelfde soldeereilanden
solderen als op de foto.

| Draad | Functie | Plek op de originele print | Klem op het eigen bord |
|---|---|---|---|
| rood | batterij + | eiland bovenaan, rechts van het midden | J1 `+` |
| zwart (dik, naast rood) | batterij − | bovenaan; op de foto niet goed te zien waar hij vastzit, controleren vóór terugzetten | J1 `−` |
| oranje | motor | eiland bovenaan links | J2 (M1 of M2) |
| grijs | motor | eiland bovenaan, rechts van oranje | J2 (de andere) |
| groen | IR-zender, anode | `TX+` | J3 DRIVE |
| bruin | IR-ontvanger (fototransistor), collector | `RX+` | J3 SIGNAL |
| zwart (dun, sensorkabel) | gemeenschappelijke kathode/emitter | `COM−` | J3 COM |

De motordraden hebben geen vastgelegde polariteit. Draait de trommel na het terugzetten de verkeerde
kant op, wissel dan oranje en grijs.

## Gemeten aan de sensor (diodestand, los van elke print)

| Meting | Uitkomst |
|---|---|
| rood op groen, zwart op zwart | 1,0 V (IR-LED geleidt; zwart is de kathode) |
| rood op zwart, zwart op groen | OL |
| rood op bruin, zwart op zwart | OL (fototransistor in het donker) |
| rood op zwart, zwart op bruin | OL |

`COM−` is dus de gemeenschappelijke massa. Op het eigen bord: JP2 op 1-2 en `com_to_vcc: false`.
