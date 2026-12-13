# Wektijd van de voerautomaat

Gemeten op 2026-12-13 met een tweede bord (ESP32-C6 rev v0.2, MAC 84:c7:bb:29:bd:48, daarna de kat)
op USB-voeding, firmware `kat.yaml` met een check-in elke 2 minuten (lokale testconfig, niet in de
repository). "Wakker" is `millis()` bij het slapen gaan (sensor "Wektijd vorige keer"), dus vanaf de
start van de app; ROM en bootloader komen daar nog bij (~0,2 s bij een koude start, minder na deep
sleep, zie onder).

## Resultaat

Een check-in zonder voeding (wekken op de timer, wifi, HA, helpers lezen, status melden, slapen):

| | Wifi verbonden | HA verbonden na wifi | Wakker |
|---|---|---|---|
| Voor (2.0.2) | 1,96 s; 10,7 s als het opgeslagen AP faalt | 1,9–12,5 s (reconnect-back-off van HA) | 4,4–23,8 s |
| Stap A: vast IP, QIO, bootloader | 0,40 s | 7,6 s (back-off) | 8,6 s |
| Stap B: + bord belt HA | 0,39 s | 0,15–0,9 s | 1,10–1,11 s (bij HA 0,15 s) |
| Stap C: + flush 150 ms, batches 10 ms | ~0,4 s | 0,08–0,77 s | 0,68 s (HA 0,08 s) tot 1,35 s (HA 0,77 s) |

De rest van de wekbeurt (app-start, helpers lezen, status) kost samen ~0,15 s. De spreiding zit
vrijwel helemaal in de HA-verbinding.

## Wat er veranderd is (firmware 2.1.0)

- **Bootloader** (`sdkconfig_options`): na een deep-sleep-wake controleert de bootloader de image
  niet opnieuw (`CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP`; bij een koude start en na OTA wel)
  en logt hij alleen fouten. Bij een koude start kostte het laden met controle 213 ms.
- **Flash in QIO** (`esp32: flash_mode: qio`): de flash van de WROOM-1-N8 kan het; het bord start
  er gewoon mee.
- **Vast IP** (`manual_ip`, substitutions `static_ip`, `gateway`, `subnet`): geen DHCP. Het adres is
  de DHCP-reservering, zodat HA het bord op hetzelfde adres blijft vinden. Kat 172.31.255.189,
  vis 172.31.255.185, gateway de FortiGate (.130), subnet /25.
- **Voorkeurs-AP** (substitution `wifi_bssid`, uit de secret `voerautomaat_wifi_bssid`): er zijn
  twee AP's met hetzelfde SSID, in huis en in de schuur. Het huis-AP staat eerst (het radio-MAC, één
  hoger dan het ethernet-MAC op het label), elk AP met het SSID is de terugval. Een BSSID staat in
  openbare wifi-databases en wijst dus het huis aan: daarom een secret.
  `fast_connect` onthoudt het AP van de laatste verbinding (BSSID en kanaal, geen scan); na een
  terugval blijft het bord dus op het schuur-AP tot dat faalt.
- **Bord belt HA** (`common/ha_dial.yaml`, `api: outgoing_connection`): HA luistert op TCP 6054 en
  heeft zelf een adres op het IoT-VLAN (172.31.255.172), dus geen firewallregel nodig. Secret
  `voerautomaat_ha_host` (ook in de Device Builder).
- **Flush** (`FLUSH_MS` 500 → 150 ms, `api: batch_delay: 10ms`): de API stuurt de status na 10 ms in
  plaats van 100 ms. Na de flush stuurt ESPHome bij het slapen een disconnect en wacht tot HA de
  verbinding sluit. Gecontroleerd: "Laatste sync" en de andere sensors komen bij elke wekbeurt aan.
- Log per fase (INFO): "Wi-Fi up at x ms", "Home Assistant connected … (at x ms)", "HA states in at
  x ms".

Niet gedaan:

- `power_save_mode: none`: zou de HA-handshake mogelijk minder laten wisselen (geen wachten op
  DTIM-beacons), maar kost meer stroom zolang het bord wakker is. Bij ~1 s per wekbeurt levert het
  weinig op; niet gemeten.
- ROM-log uitzetten via eFuse: ~50 ms winst, maar onomkeerbaar.

## Meetvalkuil

Een seriële logger die de USB-poort opent zodra die na het wekken verschijnt, reset het bord: de
wekbeurt werd dan een koude start ("Wekreden" `reset`, Heartbeat steeds 1, RTC-tellers leeg). Meet
deep-sleep-wakes daarom zonder de poort te openen (alleen kijken wanneer hij verschijnt en
verdwijnt) en lees de tijden uit de HA-sensors "Wektijd vorige keer" en "Verbindtijd HA".

## Update via de ESPHome Update Manager (2026-12-13)

2.1.0 in de Device Builder gezet (`deploy-device-builder.sh`, nu met `voerautomaat-kat.yaml`; secret
`voerautomaat_ha_host` toegevoegd aan de `secrets.yaml` van de Device Builder) en aangekondigd in
`input_text.voerautomaat_firmware_versie`. De kat (nog 2.0.2) bleef bij zijn volgende check-in
(18:28) wakker; de Update Manager compileerde met ESPHome 2026.11.3 en installeerde via OTA. Om
18:30:41 meldde het bord "Projectversie" 2.1.0, verbond HA 0,064 s na wifi en ging slapen tot de
voeding van 22:30. In totaal ~2,5 min wakker. De vis neemt 2.1.0 over bij zijn volgende check-in.
