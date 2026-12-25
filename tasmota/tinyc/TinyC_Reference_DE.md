# TinyC Sprachreferenz

**TinyC** ist eine Untermenge von C, die zu Bytecode für eine stackbasierte virtuelle Maschine kompiliert wird.
Es läuft sowohl im Browser (JavaScript-VM) als auch auf ESP32/ESP8266 (als Tasmota-Treiber XDRV_124).

> **Hinweis:** Diese deutsche Referenz folgt der englischen
> [`TinyC_Reference.md`](TinyC_Reference.md) und ist inhaltlich mit ihr
> gleichgezogen (Stand 1.6.90, Dezember 2026): gleiche Kapitel, gleiche
> eingebauten Funktionen. Bei ganz neuen Funktionen kann die englische
> Fassung kurzzeitig vorausgehen — im Zweifel gilt sie.

---

## Inhaltsverzeichnis

1. [Datentypen](#datentypen)
2. [Literale](#literale)
3. [Variablen & Gültigkeitsbereich](#variablen--gültigkeitsbereich)
4. [Operatoren](#operatoren)
5. [Kontrollfluss](#kontrollfluss)
6. [Funktionen](#funktionen)
7. [Callback-Funktionen](#callback-funktionen)
8. [Tasmota-Systemvariablen](#tasmota-systemvariablen)
9. [Arrays](#arrays)
10. [Zeichenketten](#zeichenketten)
11. [Präprozessor](#präprozessor)
12. [Kommentare](#kommentare)
13. [Typumwandlung](#typumwandlung)
14. [enum](#enum)
15. [Structs](#structs)
16. [typedef](#typedef)
17. [Schlüsselwort const](#schlüsselwort-const)
18. [Statische lokale Variablen](#statische-lokale-variablen)
19. [do-while-Schleife](#do-while-schleife)
20. [Ternärer Operator](#ternärer-operator)
21. [Eingebaute Funktionen](#eingebaute-funktionen)
22. [Multi-VM Slots (ESP32)](#multi-vm-slots-esp32)
23. [VM-Grenzen](#vm-grenzen)
24. [Gerätedateiverwaltung (IDE)](#gerätedateiverwaltung-ide)
25. [Tastenkürzel (IDE)](#tastenkürzel-ide)
26. [Beispiele](#beispiele)

---

## Datentypen

| Typ     | Größe | Beschreibung                              |
|---------|---------|-------------------------------------------|
| `int`   | 32-Bit  | Vorzeichenbehaftete Ganzzahl              |
| `float` | 32-Bit  | IEEE 754 Gleitkommazahl                   |
| `char`  | 8-Bit   | Vorzeichenloses Zeichen (maskiert auf 0xFF) |
| `byte`  | 8-Bit   | Vorzeichenloses Byte 0..255 — in Arrays **gepackt**, 1 Byte je Element *(seit 1.6.56)* |
| `bool`  | 32-Bit  | Boolescher Wert (0 = false, ungleich 0 = true) |
| `void`  | —       | Kein Wert (Rückgabetyp für Funktionen)  |

### Typ-Aliase

| Alias          | Entspricht |
|----------------|------------|
| `int32_t`      | `int`      |
| `uint32_t`     | `int`      |
| `unsigned int` | `int`      |
| `uint8_t`      | `byte`     |

---

## Literale

### Ganzzahl-Literale
```c
42          // dezimal
0xFF        // hexadezimal (Praefix 0x oder 0X)
0b1010      // binaer (Praefix 0b oder 0B)
```

### Gleitkomma-Literale
```c
3.14        // Dezimalpunkt
2.5f        // mit Float-Suffix
0.001       // fuehrende Null
```

### Zeichen-Literale
```c
'A'         // einzelnes Zeichen
'\n'        // Escape-Sequenz
'\0'        // Null-Terminator
```

**Unterstützte Escape-Sequenzen:** `\n` `\t` `\r` `\\` `\'` `\"` `\0`

### Zeichenketten-Literale
```c
"Hello"             // einfache Zeichenkette
"Line 1\nLine 2"    // mit Escape-Sequenzen
```
Zeichenketten-Literale werden für die Initialisierung von `char`-Arrays und als Argumente für Zeichenketten-Funktionen verwendet.

### Boolesche Literale
```c
true        // ergibt 1
false       // ergibt 0
```

---

## Variablen & Gültigkeitsbereich

### Globale Variablen
Außerhalb jeder Funktion deklariert. Von allen Funktionen aus zugänglich.
```c
int counter = 0;
float pi = 3.14;
char buffer[64];
```

### Persistente Variablen
Globale Variablen mit dem Schlüsselwort `persist` werden automatisch im Flash gespeichert und beim Programmstart wiederhergestellt. Dies entspricht den `p:` Variablen im Tasmota Scripter.

```c
persist float totalEnergy = 0.0;   // wird ueber Neustarts gespeichert
persist int bootCount;              // Skalar — 4 Bytes in Datei
persist char deviceName[32];        // Array — 32 Slots in Datei
```

- Nur globale Variablen können `persist` sein (keine lokalen Variablen oder Funktionsparameter)
- Persist-Variablen werden **automatisch geladen** aus einer `.pvs`-Datei (abgeleitet vom `.tcb`-Dateinamen, z.B. `/weather.pvs` für `/weather.tcb`) beim Programmstart
- Persist-Variablen werden **automatisch gespeichert** beim Stoppen des Programms (`TinyCStop`)
- `saveVars()` aufrufen zum manuellen Speichern (z.B. nach Mitternachts-Zähleraktualisierung)
- Maximal 32 Persist-Einträge pro Programm
- Binärformat — kompakt und schnell (rohe int32 Werte, Floats als bit-cast int32)

```c
persist float dval = 0.0;
persist float mval = 0.0;

void EverySecond() {
    if (tasm_hour == 0 && last_hr != 0) {
        dval = smlGet(2);  // Tageszaehler aktualisieren
        saveVars();         // sofort speichern
    }
}
```

### Watch-Variablen (Änderungserkennung)
Globale Variablen mit dem Schlüsselwort `watch` verfolgen automatisch Änderungen. Bei jedem Schreibzugriff wird der alte Wert als Schattenwert gespeichert — unverzichtbar für IOT-Monitoring.

```c
watch float power;
watch int relay;
```

- Nur skalare Globals können `watch` sein (int, float — keine Arrays oder lokale Variablen)
- Jeder Schreibzugriff speichert automatisch den vorherigen Wert und setzt ein Written-Flag
- Benötigt 2 zusätzliche Global-Slots pro Watch-Variable (Schatten + Written-Flag)

**Intrinsische Funktionen:**

| Funktion | Rückgabe | Beschreibung |
|----------|-----------|-------------|
| `changed(var)` | `int` | 1 wenn aktueller Wert vom Schattenwert abweicht |
| `delta(var)` | `int/float` | aktuell - Schatten (vorzeichenbehaftete Differenz) |
| `written(var)` | `int` | 1 wenn Variable seit letztem `snapshot()` zugewiesen wurde |
| `snapshot(var)` | `void` | Schatten = aktuell, Written-Flag löschen |

```c
watch float power;

void EverySecond() {
    power = sensorGet("ENERGY#Power");
    if (changed(power)) {
        float diff = delta(power);
        // auf Leistungsaenderung reagieren
        snapshot(power);  // Aenderung bestaetigen
    }
}
```

### Geteilte Variablen (UDP) — das Schlüsselwort `global`

Eine skalare globale Variable, die mit dem Schlüsselwort `global` deklariert wird, wird automatisch mit anderen Tasmota-Geräten über UDP-Multicast geteilt — das direkte Äquivalent zu Scripter-`g:`-Variablen. **Eine Zuweisung sendet den neuen Wert automatisch per Broadcast**; die Firmware **aktualisiert die Variable automatisch**, wenn ein passender benannter Wert von einem anderen Gerät eintrifft. Es sind keine expliziten `udpSend`/`udpRecv`-Aufrufe nötig (diese bleiben für Arrays/Strings/manuelle Steuerung verfügbar — siehe UDP-Multicast).

```c
global int   mh_pwr;     // schreiben -> Broadcast im Netzwerk als "mh_pwr"
global float btemp;      // automatisch aktualisiert, wenn ein anderes Geraet "btemp" sendet

void EverySecond() {
    mh_pwr = 1;                                         // sendet mh_pwr=1
    matterSetFloat(ep, CLUSTER_TEMP, 0, btemp, 100);   // nutzt den zuletzt empfangenen btemp
}
```

- Nur skalare Globals (`int`/`float`) können `global` sein; der **Variablenname ist der geteilte Schlüssel** (entspricht dem Scripter-`g:<name>`).
- Multicast-Gruppe `239.255.255.250:1999`; der Socket initialisiert sich bei der ersten Verwendung automatisch (siehe UDP-Multicast für das Wire-Protokoll + `UdpCall()`).
- Mit den anderen Speicher-Schlüsselwörtern kombinierbar: `global watch int x;` um auch eingehende Änderungen zu erkennen (`written(x)`/`changed(x)` feuern bei UDP-Updates), oder `global persist float y;` um zusätzlich einen Neustart zu überstehen.

### Lokale Variablen
Innerhalb von Funktionen oder Blöcken deklariert. Blockbasierter Gültigkeitsbereich (neuer Bereich pro `{ }`).
```c
void myFunc() {
    int x = 10;        // lokal in myFunc
    if (x > 5) {
        int y = 20;    // lokal in diesem Block
    }
    // y ist hier nicht zugaenglich
}
```

### Funktionsparameter
Skalare werden als Wert übergeben, Arrays als Referenz.
```c
void process(int value, int data[]) {
    // value ist eine Kopie, data ist eine Referenz
}
```

---

## Operatoren

### Arithmetisch
| Op  | Beschreibung   | Typen              |
|-----|----------------|--------------------|
| `+` | Addition       | int, float, char[] |
| `-` | Subtraktion    | int, float         |
| `*` | Multiplikation | int, float         |
| `/` | Division       | int, float         |
| `%` | Modulo         | nur int            |
| `-` | Unäre Negation | int, float        |

**Hinweis:** Für `char[]`-Variablen führt `+` eine Zeichenkettenverkettung durch (siehe [Zeichenketten](#zeichenketten)).

### Vergleich
| Op   | Beschreibung         |
|------|----------------------|
| `==` | Gleich               |
| `!=` | Ungleich             |
| `<`  | Kleiner als          |
| `>`  | Größer als         |
| `<=` | Kleiner oder gleich  |
| `>=` | Größer oder gleich |

### Logisch
| Op     | Beschreibung                       |
|--------|------------------------------------|
| `&&`   | Logisches UND (Kurzschluss)        |
| `\|\|` | Logisches ODER (Kurzschluss)       |
| `!`    | Logisches NICHT                    |

### Bitweise
| Op  | Beschreibung    |
|-----|-----------------|
| `&` | UND             |
| `\|`| ODER            |
| `^` | XOR             |
| `~` | NICHT           |
| `<<`| Linksverschiebung  |
| `>>`| Rechtsverschiebung |

### Zuweisung
| Op  | Beschreibung                                           |
|-----|--------------------------------------------------------|
| `=` | Zuweisen (für `char[]`: Zeichenketten-Kopie)          |
| `+=`| Addieren und zuweisen (für `char[]`: Zeichenkette anfügen) |
| `-=`| Subtrahieren und zuweisen                              |
| `*=`| Multiplizieren und zuweisen                            |
| `/=`| Dividieren und zuweisen                                |

### Inkrement / Dekrement
```c
++x     // Prae-Inkrement
--x     // Prae-Dekrement
x++     // Post-Inkrement
x--     // Post-Dekrement
```

### Operatorvorrang (höchste bis niedrigste Priorität)

1. Postfix: `x++` `x--` `a[i]` `f()` `(type)`
2. Unär: `++x` `--x` `-x` `!x` `~x`
3. Multiplikativ: `*` `/` `%`
4. Additiv: `+` `-`
5. Verschiebung: `<<` `>>`
6. Relational: `<` `>` `<=` `>=`
7. Gleichheit: `==` `!=`
8. Bitweises UND: `&`
9. Bitweises XOR: `^`
10. Bitweises ODER: `|`
11. Logisches UND: `&&`
12. Logisches ODER: `||`
13. Zuweisung: `=` `+=` `-=` `*=` `/=`

---

## Kontrollfluss

### if / else
```c
if (condition) {
    // ...
}

if (condition) {
    // ...
} else {
    // ...
}

if (a > 0) {
    // ...
} else if (a == 0) {
    // ...
} else {
    // ...
}
```

### while-Schleife
```c
while (condition) {
    // ...
    if (done) break;
    if (skip) continue;
}
```

### do-while-Schleife
Der Rumpf wird **mindestens einmal** ausgeführt, bevor die Bedingung geprüft wird:
```c
int i = 0;
do {
    process(i);
    i++;
} while (i < 10);

// Der Rumpf laeuft auch dann einmal, wenn die Bedingung von Anfang an falsch ist:
do {
    init();
} while (0);
```

### for-Schleife
```c
for (int i = 0; i < 10; i++) {
    // ...
}

// alle Teile optional:
for (;;) {
    // Endlosschleife
    break;
}
```

### switch / case
```c
switch (value) {
    case 1:
        // ... Durchfall!
    case 2:
        // ...
        break;
    default:
        // ...
        break;
}
```
**Hinweis:** Fälle fallen durch, sofern nicht `break` verwendet wird (wie in Standard-C).

### break / continue
- `break;` — verlasse die innerste Schleife oder switch-Anweisung
- `continue;` — springe zur nächsten Iteration der innersten Schleife

---

## Funktionen

### Deklaration
```c
int add(int a, int b) {
    return a + b;
}

void doSomething() {
    // kein Rueckgabewert noetig
}
```

### Einstiegspunkt
Jedes Programm muss eine `main()`-Funktion haben:
```c
int main() {
    // Programm startet hier
    return 0;
}
```

### Rekursion
Vollständig unterstützt:
```c
int factorial(int n) {
    if (n <= 1) return 1;
    return n * factorial(n - 1);
}
```

### Array-Parameter
Arrays werden als Referenz übergeben:
```c
void fill(int arr[], int size, int value) {
    for (int i = 0; i < size; i++) {
        arr[i] = value;
    }
}
```

---

## Callback-Funktionen

TinyC unterstützt **Callback-Funktionen**, die Tasmota automatisch bei bestimmten Ereignissen aufruft.
Definieren Sie einfach Funktionen mit diesen bekannten Namen — keine Registrierung erforderlich.

### Verfügbare Callbacks

| Funktion | Tasmota-Hook | Wann aufgerufen | Anwendungsfall |
|----------|-------------|-----------------|----------------|
| `EveryLoop()` | FUNC_LOOP | Jede Hauptschleifen-Iteration (~1–5 ms) | Ultraschnelles Polling, Bit-Banging, zeitkritische E/A |
| `Every50ms()` | FUNC_EVERY_50_MSECOND | Alle 50 ms (20x/Sek.) | Schnelles Polling, Funkempfang, Sensorabtastung |
| `Every100ms()` | FUNC_EVERY_100_MSECOND | Alle 100 ms (10x/Sek.) | Mittleres Polling, Display-Aktualisierungen, Entprellen |
| `EverySecond()` | FUNC_EVERY_SECOND | Jede Sekunde | Periodische Aufgaben, Zähler, langsames Polling |
| `JsonCall()` | FUNC_JSON_APPEND | Telemetriezyklus (~300s) | JSON zu MQTT-Telemetrie hinzufügen |
| `WebPage()` | FUNC_WEB_ADD_MAIN_BUTTON | Seitenladen (einmalig) | Diagramme, benutzerdefiniertes HTML, Skripte |
| `WebCall()` | FUNC_WEB_SENSOR | Webseitenaktualisierung (~1s) | Sensorzeilen zur Tasmota-Weboberfläche hinzufügen |
| `WebUI()` | AJAX /tc_ui Aktualisierung | Alle 2s + bei Widget-Änderung | Interaktives Widget-Dashboard (Schaltflächen, Regler usw.) |
| `UdpCall()` | UDP-Paket empfangen | Bei jeder Multicast-Variable | Eingehende UDP-Variablen verarbeiten |
| `WebOn()` | Benutzerdefinierter HTTP-Endpunkt | Bei Anfrage an `webOn()`-URL | REST-APIs, JSON-Endpunkte, Webhooks |
| `TaskLoop()` | FreeRTOS-Task (ESP32) | Kontinuierliche Schleife im eigenen Task | Hintergrundverarbeitung, unabhängig vom Haupt-Thread |
| `CleanUp()` | FUNC_SAVE_BEFORE_RESTART | Vor Geräte-Neustart | Dateien schließen, Daten sichern, Ressourcen freigeben |
| `TouchButton(btn, val)` | Touch-Ereignis | Bei GFX-Button/Slider-Berührung | Touch-Button-Drücke und Slider-Änderungen behandeln |
| `HomeKitWrite(dev, var, val)` | HomeKit-Schreibzugriff | Wenn Apple Home einen Wert ändert | Licht, Schalter, Steckdose von Apple Home steuern |
| `Command(char cmd[])` | Benutzerdefinierter Konsolenbefehl | Wenn Benutzer registriertes Präfix in Konsole eingibt | Benutzerdefinierte Tasmota-Befehle verarbeiten (z.B. MP3Play, MP3Stop) |
| `Event(char cmd[])` | Tasmota-Event-Regel-Trigger | Bei `Event`-Befehl aus Regeln oder Konsole | Auf Tasmota-Regel-Events reagieren |
| `OnExit()` | Skript-Stopp | Wenn VM gestoppt oder Skript ersetzt wird | Serielle Ports schließen, Ressourcen freigeben |
| `OnMqttConnect()` | FUNC_MQTT_SUBSCRIBE | MQTT-Broker verbunden (bei jeder Verbindung und Neuverbindung) | Topics abonnieren, Status publizieren |
| `OnMqttDisconnect()` | mqtt_disconnected Flag | MQTT-Broker getrennt | Offline-Status setzen, Publizierung stoppen |
| `OnMqttData(char topic[], char payload[])` | FUNC_MQTT_DATA | Nachricht auf abonniertem Topic eingetroffen | Fernbefehle verarbeiten, Sensordaten empfangen |
| `OnInit()` | Erstes FUNC_NETWORK_UP | Einmal nach erster WiFi-Verbindung | Einmalige Init: Dienste starten, MQTT abonnieren |
| `OnWifiConnect()` | FUNC_NETWORK_UP | WiFi/Netzwerk verbunden (jedes Mal) | Reconnect-Behandlung |
| `OnWifiDisconnect()` | FUNC_NETWORK_DOWN | WiFi/Netzwerk getrennt | Netzwerkabhängige Aufgaben pausieren |
| `OnTimeSet()` | FUNC_TIME_SYNCED | NTP-Zeit synchronisiert | Zeitbasierte Aktionen planen |

### Ausführungsmodell

1. **`main()`** läuft zuerst in einem FreeRTOS-Task (ESP32) — `delay()` funktioniert als echte blockierende Verzögerung
2. Nach dem Anhalten von main bleiben **Globale und Heap erhalten** — sie werden NICHT freigegeben
3. Tasmota ruft periodisch Ihre Callbacks auf, die Globale lesen/ändern können
4. Callbacks laufen synchron mit einer Instruktionsbegrenzung — kein `delay()` erlaubt
5. Wenn `TaskLoop()` definiert ist, läuft es im selben FreeRTOS-Task nach dem Anhalten von main() — `delay()` funktioniert, läuft unabhängig von Tasmota's Haupt-Thread

### Nebenläufigkeitsmodell — eine VM pro Slot

Jeder Slot hat genau **eine VM** — einen Operandenstack, einen Aufrufstack, einen
Programmzähler — und sie ist **nicht wiedereintrittsfähig**. Zwei Threads können
ihren Bytecode ausführen wollen:

- **Der eigene Task des Slots** (ESP32): wo `main()` läuft und danach `TaskLoop()`
  sowie ein etwaiger `spawnTask()`-Worker. `delay()` und blockierende Netzwerk-I/O
  sind hier erlaubt.
- **Tasmotas Hauptschleife (`loopTask`)**: wo jeder *Callback* ausgelöst wird —
  `EverySecond`, `Every100ms`, `WebCall`, `WebUI`, `Command`, `Event`, Timer,
  MQTT-Callbacks und Out-of-band-Schreibzugriffe auf Watch-Variablen.

Nur einer von beiden darf zu einem Zeitpunkt VM-Bytecode ausführen. Was tatsächlich
passiert, hängt davon ab, was der eigene Task des Slots gerade tut:

| Task-Zustand des Slots | Callbacks auf `loopTask` | Anmerkungen |
|---|---|---|
| `main()` angehalten, kein Worker | **laufen normal** | Der Standardfall. Die VM ist zwischen Callbacks im Leerlauf — völlig sicher, kein Nachdenken nötig. |
| `TaskLoop()`, **kurze** Iterationen | **laufen, verschränkt** | Der VM-Mutex serialisiert sie: Callbacks schieben sich zwischen die Iterationen. Ideal für schnelle Modbus-/Seriell-Abfragen (Sub-Millisekunde). |
| `TaskLoop()`, **lange/blockierende** Iteration | **werden währenddessen verworfen** | Eine lange Iteration hält den VM-Mutex; Callbacks, die dabei anfallen, werden übersprungen. Iterationen kurz und nicht-blockierend halten. |
| `spawnTask()`-Worker aktiv | **laufen, drop-on-busy** | Auf dem ESP32 läuft der Worker in seiner **eigenen** VM (Dual-Context, Standard), daher verteilt die primäre VM weiter `EverySecond` / `WebCall` / `WebUI` / `Command` — ein Worker **und** lokales UI auf einem Slot. Ein Callback, der anfällt während der Worker den VM-Mutex hält, wird übersprungen (best-effort), ohne loopTask zu blockieren. Nur **ein** `spawnTask` pro Slot. |

> **Dual-Context-Worker-VM — Standard auf ESP32 (`USE_TINYC_WORKER_VM`).** Ein
> `spawnTask()`-Worker erhält seine **eigene** VM (privater Operandenstack / Aufruframes), die sich das
> `globals[]` und den **Heap** des Slots teilt — so können ein Hintergrund-Worker
> **und** ein lokales Web-UI / LCD / `EverySecond` auf **demselben** Slot koexistieren. Arrays —
> auch lokale — funktionieren im Worker (nach 1.6.73; bis 1.6.73 war jedes Array über 16
> Elementen dort ein BOUNDS-Fehler, bei solcher Firmware `TaskLoop()` nehmen); der Worker
> belegt im gemeinsamen Heap nichts selbst. Benutzen Worker und Callback dasselbe Array, teilen
> sie den Puffer — Daten also über skalare `global`-Variablen / den Share-Store übergeben.
> Schreibzugriffe auf globals[] sind per Lock geschützt; Callbacks
> nutzen drop-on-busy am VM-Mutex, ohne loopTask zu blockieren.

> **Deaktivieren — `USE_TINYC_NO_WORKER_VM`.** Mit diesem Flag gebaut, kehrt das Verhalten
> zum Legacy-Pfad zurück: ein Worker leiht sich die einzige gemeinsame VM des Slots und der
> Slot wird **kopflos** — `EverySecond` / `WebCall` / `WebUI` / `Command` feuern für diesen
> Slot nicht mehr, solange der Worker lebt. Nur einsetzen, um den kleinen VM-Overhead pro
> Worker auf einem Slot zu sparen, der keine lokalen Callbacks braucht. (Der ESP8266 hat einen
> einzigen Slot und kein `spawnTask`, dort greift dies also nicht.)

> ⚠️ **Ein ausgelassener Web-Callback erscheint als NICHTS — keine Zeile, kein Fehler, kein
> Logeintrag.** „Werden währenddessen verworfen“ in der Tabelle oben ist etwas anderes als
> ein verpasster `EverySecond`-Tick: ein ausgelassener `WebCall()` bedeutet, dass die
> Sensorzeilen dieses Slots auf der ausgelieferten Seite **fehlen**, und ein ausgelassener
> `WebPage()`, dass sein **gesamtes** Zeichenprogramm fehlt — Canvas, Diagramm, Knöpfe. Der
> Browser bekommt eine gültige, vollständige, nur kürzere Seite. Von außen liest sich das als
> Flackern oder als Diagramm, das „manchmal nicht da ist“, und die naheliegenden Verdächtigen
> sind der Browser, das WLAN oder das eigene HTML.
>
> **In einer Minute festgestellt.** Dieselbe Seite zehn- bis fünfzehnmal holen und zählen, wie
> oft der eigene Block erscheint. Dann dasselbe gegen einen `webOn`-Endpunkt desselben
> Skripts. `webOn` wartet bis zu `TC_WEBON_HALTED_WAIT_MS` (1500 ms) auf die VM und wird
> deshalb fast immer bedient. Liefert `webOn` 25/25, während `WebCall`/`WebPage` bei 11/12 und
> 4/8 stehen, ist die Antwort VM-Konkurrenz mit dem eigenen `TaskLoop` — und sonst nichts.
> (Das sind Rolfs gemessene Zahlen an `max30102.tc` vom 2026-08-07 bei `delay(10)`. Die
> Schleife auf `delay(30)` anzuheben brachte den Canvas von 4/8 auf 11/12 — was die Ursache
> beweist, aber zwei Drittel der Abtastrate kostet. Also eine Diagnose, keine Lösung.)
>
> **Seit dem 2026-08-07 wartet der Seitenaufbau** auf das nächste nutzbare Fenster des Slots,
> statt ihn auf der Stelle auszulassen — gedeckelt auf 400 ms für die ganze Seite
> (`TC_WEB_PASS_BUDGET_MS`), damit ein einzelner klemmender Slot nicht den Rest aufhält.
> Auslassungen, die trotzdem passieren, werden **gezählt**: das nackte Konsolenkommando
> `TinyC` meldet `"WebSkip":N` je Slot, `TinyCInfo` zeigt es in den Webzeilen. Ein `WebSkip`,
> der stetig steigt, ist die Firmware, die einem sagt: dieser Slot ist zu beschäftigt, um sich
> selbst zu zeichnen.
>
> **Die bauliche Lösung ist, schweres Zeichnen aus `WebPage()` in einen `webOn`-Endpunkt zu
> verlegen** und auf der Hauptseite nur einen kleinen Lader zu lassen. Der bekommt die längere
> Wartezeit, wird unabhängig abgerufen statt die Seite aufzuhalten, und die Nutzlast wird nur
> geholt, wenn wirklich jemand hinsieht.
>
> ⚠️ **Wo das `delay()` steht, entscheidet, ob Callbacks überhaupt drankommen.** Die
> Reentranz-Sperre lässt einen Callback aus, sobald die VM tiefer als einen Aufruframe geparkt
> ist. Ein `TaskLoop()`, das `delay()` **direkt im eigenen Rumpf** aufruft, parkt in Tiefe 1
> und kommt durch; dasselbe `delay()` in eine Hilfsfunktion verlegt parkt in Tiefe 2, und ab da
> bleibt nur noch die Lücke von einem Tick zwischen den Iterationen. Gleiches Skript, gleiche
> Rate, eine Umstrukturierung dazwischen — und nichts im Quelltext deutet darauf hin.

**Das Muster nach der Arbeitslast wählen:**

1. **Gelegentliche blockierende I/O + lokales UI → Single-Task, kein Worker.** Den
   blockierenden Aufruf (z. B. ein Wechselrichter-/Powerwall-`httpGet`) direkt in
   `EverySecond` auf `loopTask` ausführen; das LCD in `EverySecond` zeichnen und die
   Web-Zeilen in `WebCall`. Ein ~1–2 s Stillstand pro Abfrage ist kooperativ und wird
   von Tasmota toleriert — so hat die Scripter-Engine über Monate Displays +
   blockierendes TLS betrieben. Einen Worker nur dann einsetzen, wenn die
   Hintergrundarbeit lang oder kontinuierlich genug ist, dass ein Stillstand pro
   Sekunde inakzeptabel ist.
2. **Kurzes, häufiges Hintergrund-Polling + lokales UI → `TaskLoop()`.**
   Sub-Millisekunden-Iterationen (Modbus, Seriell) verschränken sich über den
   VM-Mutex sauber mit Callbacks. Jede Iteration kurz und nicht-blockierend halten,
   damit Callbacks nicht ausgehungert werden.
3. **Lange / kontinuierliche blockierende Arbeit + lokales UI → `spawnTask()`
   (Dual-Context, Standard).** Auf dem ESP32 läuft der Worker in seiner eigenen VM, daher
   feuern `EverySecond` / `WebCall` weiter auf der primären VM — LCD / Web-Zeilen lokal
   zeichnen, während der Worker blockiert. Daten über skalare `global`-Variablen / den
   Share-Store übergeben (Arrays im Worker gehen erst nach 1.6.73, vorher `TaskLoop()`). (Bei einem `USE_TINYC_NO_WORKER_VM`-Build
   wird der Slot stattdessen kopflos — dann Ergebnisse als `global` (UDP)-Variablen
   veröffentlichen und aus einem zweiten Slot oder Gerät rendern.)

> **Niemals** Display- oder Web-Widget-Syscalls (`dspText`, `webButton`, …) aus einem
> `spawnTask`-Worker aufrufen — sie verändern geteilten Tasmota-Zustand, der
> `loopTask` gehört, und lösen einen Hard-Reset des Geräts aus. Einen Worker auf
> Berechnung, Netzwerk und Datei-I/O beschränken.

### Tasmota-Ausgabefunktionen

Verwenden Sie diese Funktionen in Callbacks, um Daten an Tasmota zu senden:

| Funktion | Beschreibung | Verwenden in |
|----------|-------------|--------------|
| `responseAppend(buf)` | Char-Array an JSON-Telemetrie anfügen (-> `ResponseAppend_P`) | `JsonCall()` |
| `responseAppend("literal")` | Zeichenketten-Literal an JSON-Telemetrie anfügen | `JsonCall()` |
| `webSend(buf)` | Char-Array an Webseite senden (-> `WSContentSend`) | `WebPage()` / `WebCall()` / `WebOn()` |
| `webSend("literal")` | Zeichenketten-Literal an Webseite senden | `WebPage()` / `WebCall()` / `WebOn()` |
| `webFlush()` | Web-Inhaltspuffer zum Client leeren (-> `WSContentFlush`) | `WebPage()` / `WebCall()` / `WebOn()` |
| `webRawMode()` | Innerhalb eines `WebOn()`-Handlers: den Antwortaufbau auf **Rohbytes** umstellen. Danach wird NICHTS mehr automatisch erzeugt — die vollständige HTTP-Antwort muss selbst geschrieben werden (Statuszeile + Kopfzeilen + Leerzeile + Rumpf). | `WebOn()` |
| `webRawWrite(char buf[])` | `buf` als Rohbytes an den TCP-Client schreiben. Streamt über die übliche `tc_stream_ref`-Zerteilung (256 B je Block), beliebig große Nutzlasten sind also möglich. Ersetzt `webSend()` im Roh-Modus. | `WebOn()` |
| `webKeepAlive()` | Die Antwort als keep-alive kennzeichnen. Das Rahmenwerk hält die TCP-Verbindung nach dem Handler offen, sodass derselbe Client eine weitere Anfrage ohne Neuverbindung senden kann. Benötigt `USE_HTTP_KEEPALIVE` in der Firmware (auf ESP32 Standard). | `WebOn()` |
| `webSendFile("filename")` | Dateiinhalt vom Dateisystem an Webseite senden | `WebPage()` / `WebCall()` / `WebUI()` / `WebOn()` |
| `addCommand("prefix")` | Benutzerdefiniertes Konsolen-Befehlspräfix registrieren (z.B. `"MP3"` -> MP3Play, MP3Stop) | `main()` |
| `responseCmnd(buf)` | Char-Array als Konsolenbefehls-Antwort senden | `Command()` |
| `responseCmnd("literal")` | Zeichenketten-Literal als Konsolenbefehls-Antwort senden | `Command()` |

### Webseitenformat

Verwenden Sie Tasmota's `{s}` `{m}` `{e}` Makros in `webSend()`, um Tabellenzeilen zu erstellen:
- `{s}` — Zeile beginnen (Beschriftungsspalte)
- `{m}` — Mitte (Wertspalte)
- `{e}` — Zeile beenden

Beispiel: `"{s}Temperature{m}25.3 °C{e}"` wird als beschriftete Zeile auf der Webseite dargestellt.

### JSON-Telemetrieformat

Verwenden Sie `responseAppend()`, um JSON-Fragmente hinzuzufügen. Beginnen Sie mit einem Komma:
- `",\"Sensor\":{\"Temp\":25}"` wird an das Telemetrie-JSON angefügt

### Beispiel

```c
int counter = 0;

void EverySecond() {
    counter++;
}

void JsonCall() {
    // Fuegt an Tasmota MQTT-Telemetrie-JSON an
    char buf[64];
    sprintf(buf, ",\"TinyC\":{\"Count\":%d}", counter);
    responseAppend(buf);
}

void WebCall() {
    // Fuegt eine Zeile zur Tasmota-Webseite hinzu
    char buf[64];
    sprintf(buf, "{s}TinyC Counter{m}%d{e}", counter);
    webSend(buf);
}

int main() {
    counter = 0;
    return 0;
}
```

**Ergebnis:** Nach dem Hochladen und Ausführen zeigt die Tasmota-Webseite eine "TinyC Counter"-Zeile, die jede Sekunde hochzählt, und die MQTT-Telemetrie enthält `,"TinyC":{"Count":N}`.

### Benutzerdefinierte Konsolenbefehle

Skripte können benutzerdefinierte Tasmota-Konsolenbefehle mit `addCommand("prefix")` registrieren. Wenn ein Benutzer z.B. `MP3Play Sound.mp3` in der Konsole eingibt, erkennt Tasmota das Präfix `"MP3"`, extrahiert den Unterbefehl `"PLAY SOUND.MP3"` und ruft `Command("PLAY SOUND.MP3")` im Skript auf.

**Hinweis:** Tasmota konvertiert das Befehls-Topic in Großbuchstaben, daher kommen Unterbefehle als `"PLAY"`, `"STOP"` usw. an. Daten nach einem Leerzeichen (Dateinamen, Zahlen) behalten ihre ursprüngliche Groß-/Kleinschreibung.

```c
int volume = 15;

void Command(char cmd[]) {
    char buf[64];
    if (strFind(cmd, "PLAY") == 0) {
        // Play verarbeiten
        responseCmnd("Playing");
    } else if (strFind(cmd, "STOP") == 0) {
        responseCmnd("Stopped");
    } else if (strFind(cmd, "VOL") == 0) {
        char arg[16];
        strSub(arg, cmd, 4, 0);  // alles nach "VOL " extrahieren
        volume = atoi(arg);
        sprintf(buf, "Volume: %d", volume);
        responseCmnd(buf);
    } else {
        responseCmnd("Unknown: Play|Stop|Vol");
    }
}

int main() {
    addCommand("MP3");   // Praefix "MP3" registrieren
    return 0;
}
```

**Ergebnis:** Die Eingabe von `MP3Play` in der Tasmota-Konsole ruft `Command("PLAY")` auf, `MP3Vol 20` ruft `Command("VOL 20")` auf.

### TaskLoop-Beispiel (ESP32)

```c
int counter = 0;

void TaskLoop() {
    counter++;
    char buf[64];
    sprintf(buf, "TaskLoop count=%d", counter);
    addLog(buf);       // erscheint im Tasmota-Konsolenlog
    delay(1000);       // echte 1-Sekunden-Verzoegerung, blockiert Tasmota nicht
}

void JsonCall() {
    char buf[64];
    sprintf(buf, ",\"TinyC\":{\"Count\":%d}", counter);
    responseAppend(buf);
}

int main() {
    addLog("TaskLoop demo starting");
    return 0;
}
```

**Ergebnis:** `TaskLoop()` läuft unabhängig in einem FreeRTOS-Task und erhöht den Zähler jede Sekunde. `JsonCall()` meldet den Zähler in der MQTT-Telemetrie. Beide laufen gleichzeitig — der Mutex stellt sicheren VM-Zugriff sicher.

### Wichtige Hinweise

- Callbacks müssen **schnell** sein — maximal 200.000 Instruktionen (ESP32) / 20.000 (ESP8266) pro Aufruf
- Kein `delay()` in Callbacks (begrenzt auf 100ms falls aufgerufen) — außer `TaskLoop()`, das echte Verzögerungen unterstützt
- `main()` muss zurückkehren (nicht endlos schleifen), damit Callbacks aktiviert werden
- Nur die acht oben genannten bekannten Namen werden erkannt
- Der Compiler erkennt diese Funktionsnamen automatisch und bettet sie in die Binärdatei ein
- `EveryLoop()` läuft bei jeder Hauptschleifen-Iteration (~1–5 ms) — halten Sie es **sehr kurz**, um Tasmota nicht zu blockieren
- `Every50ms()` ist ideal für schnelles, nicht-blockierendes E/A-Polling (SPI-Funk, GPIO usw.)
- `Every100ms()` eignet sich für Display-Aktualisierungen, Tasten-Entprellen und mittlere Sensorleseraten
- Verwenden Sie `WebPage()` für einmaligen Seiteninhalt (Diagramme, Skripte) — wird einmal beim Laden der Seite aufgerufen
- Verwenden Sie `WebCall()` für Sensor-ähnliche Zeilen, die periodisch aktualisiert werden
- Verwenden Sie `UdpCall()` zur Verarbeitung eingehender UDP-Multicast-Variablen
- `TaskLoop()` läuft in einem eigenen FreeRTOS-Task (nur ESP32) — kann `delay()` frei verwenden, VM-Zugriff ist Mutex-serialisiert mit Haupt-Thread-Callbacks

### Dynamische Task-Erzeugung (ESP32)

Über den festen `TaskLoop()` hinaus kann **ein zusätzlicher Hintergrund-Task pro Slot** dynamisch per Namen gestartet werden (der Task-Pool ist global — bis zu 4 gleichzeitig über alle Slots). Jeder gespawnte Task teilt sich den VM-Zustand des aufrufenden Slots — Globals, Heap, Konstanten — und läuft parallel zu `main()`, Callbacks und `TaskLoop()`. Ideal als Ersatz für einmalige Timer, verzögerte Jobs oder lang laufende Hintergrundarbeiter. **Hinweis:** nur ein spawnTask pro Slot — siehe „Ein Worker pro Slot" weiter unten.

| Funktion | Beschreibung |
|----------|--------------|
| `spawnTask(char name[])` | Startet einen FreeRTOS-Task, der `name()` aufruft. Gibt Pool-Slot 0..3 zurück oder -1 bei Fehler. Stack-Default **5 KB** |
| `spawnTask(char name[], int stack_kb)` | Gleich, aber mit anpassbarer Stack-Größe (auf 3..16 KB begrenzt) |
| `killTask(char name[])` | Kooperativer Stopp: setzt ein Flag, das der Task beim nächsten Instruktions- oder `delay()`-Boundary erkennt. Gibt 0 bei Signal, -1 falls nicht laufend |
| `taskRunning(char name[])` | Gibt 1 zurück, wenn ein Task mit diesem Namen im aktuellen Slot läuft, sonst 0 |

**Name muss ein String-Literal sein** — der Compiler erzwingt dies und trägt das Ziel zur Compile-Zeit in die Bytecode-Funktionstabelle ein. Dynamische Namen (Variablen/Ausdrücke) werden nicht unterstützt. Ein Literal, das keine im Programm definierte Funktion benennt, ist ein Compile-Fehler.

**Stack-Größe-Leitfaden** (Default 5 KB reicht für die meisten Worker):
- **3 KB** — absolutes Minimum, nur sicher wenn der Worker kein `addLog` / `sprintf*` / VM-Syscalls außer Arithmetik und `delay()` nutzt
- **5 KB** (Default) — triviale Worker mit `addLog` + `delay`-Schleifen
- **6–8 KB** — `httpGet` über HTTP (ohne TLS), kleines JSON-Parsing
- **10–16 KB** — `httpGet` über HTTPS/TLS, großes JSON-Parsing, komplexe Worker-Pipelines

**Semantik:**

- **Geteilte VM**: Gespawnte Tasks sehen und verändern die gleichen Globals/Heap wie `main()`. Ideal für Worker-Jobs, die globalen Zustand aktualisieren.
- **Ein Worker pro Slot**: Pro Slot darf nur **ein** spawnTask laufen. Ein zweites `spawnTask(...)` auf einem Slot mit bereits aktivem Worker — **auch mit anderem Namen** — gibt -1 zurück und loggt einen Fehler. Die einzelne VM/der Mutex des Slots kann keine zwei parallelen Worker treiben: der zweite liefe, aber der **erste friert nach einer Schleife stillschweigend ein** (kein Crash, kein Log). Den Rest in `TaskLoop()` erledigen oder in den laufenden Worker integrieren; zum Wechseln erst `killTask(...)` + `taskRunning(...)` pollen.
- **Kooperatives Töten**: `killTask` ist nicht-blockierend. Der Task terminiert am nächsten Instruktions-Boundary oder nachdem das laufende `delay()` aufwacht. Verwenden Sie `while (taskRunning("foo")) delay(10);` zum Warten.
- **Mutex-Disziplin**: SpawnTasks ehren denselben Mutex wie `TaskLoop()`. `delay()` in einem SpawnTask gibt den Mutex frei, sodass andere Tasks und Callbacks laufen können.
- **Auto-Cleanup**: Beim Stoppen des Scripts (TinyCStop) werden alle gespawnten Tasks signalisiert und erhalten 2 s zum Beenden.
- **Keine Argumente**: Die gespawnte Funktion nimmt keine Parameter; ihr Rückgabewert wird ignoriert.

**Beispiel — einmaliger verzögerter Job:**

```c
void Blinker() {
    for (int i = 0; i < 5; i++) {
        gpioWrite(2, 1); delay(200);
        gpioWrite(2, 0); delay(200);
    }
}

void Command(char s[]) {
    if (strcmp(s, "BLINK") == 0) {
        if (taskRunning("Blinker")) {
            addLog("Blinker bereits aktiv");
        } else {
            spawnTask("Blinker");
        }
    }
}

int main() { return 0; }
```

`TinyCCmd BLINK` in der Konsole spawnt den Blinker ohne die Konsole zu blockieren. Ein zweites `TinyCCmd BLINK` während des Blinkens wird abgelehnt.

**Beispiel — paralleler Hintergrund-Downloader:**

```c
char url[] = "http://example.com/data.json";
int download_done = 0;
char body[2048];

void Downloader() {
    int rc = httpGet(url, body, sizeof(body));
    download_done = (rc > 0) ? 1 : -1;
}

void EverySecond() {
    if (download_done == 1) {
        addLog("Download ok");
        download_done = 0;
    } else if (download_done == -1) {
        addLog("Download fehlgeschlagen");
        download_done = 0;
    }
}

int main() {
    spawnTask("Downloader", 6);  // 6 KB Stack fuer HTTPS
    return 0;
}
```

**Beispiel — tötbarer Worker:**

```c
int worker_ticks = 0;

void Worker() {
    while (1) {
        worker_ticks++;
        delay(500);
    }
}

void Command(char s[]) {
    if (strcmp(s, "START") == 0 && !taskRunning("Worker")) spawnTask("Worker");
    if (strcmp(s, "STOP")  == 0) killTask("Worker");
}

int main() { return 0; }
```

**Grenzen:**

- Max. 4 gleichzeitige gespawnte Tasks **pro Gerät** (gemeinsamer Pool über alle VM-Slots)
- Funktionsname max. 23 Zeichen
- Stack 2..12 KB, Default 3 KB — für HTTPS / JSON / große Puffer auf 6+ erhöhen
- ESP8266: Alle vier Aufrufe geben -1 zurück (nicht unterstützt)

---

## Tasmota-Systemvariablen

TinyC stellt virtuelle `tasm_*`-Variablen bereit, die den Tasmota-Systemzustand direkt lesen/schreiben. Sie werden wie normale Variablen verwendet — keine Funktionsaufrufe nötig. Der Compiler übersetzt sie automatisch in Syscalls.

### Verfügbare Variablen

| Variable | Typ | L/S | Beschreibung |
|----------|-----|-----|--------------|
| `tasm_wifi` | int | lesen | **Netzwerk aktiv** (1 = aktiv, 0 = aus). Trotz Name NICHT nur WLAN — es ist `!network_down`, also 1 sobald **WLAN *oder* Ethernet** eine Verbindung hat. Sicher zum Gaten von Boot-Netzwerkaufrufen auf reinen LAN-Geräten. |
| `tasm_net` | int | lesen | Alias von `tasm_wifi` (klarerer Name) — 1 = Netzwerk (WLAN oder Ethernet) aktiv |
| `tasm_eth` | int | lesen | 1 = Ethernet-Verbindung aktiv (hat IP); liest 0 auf reinen WLAN-/ESP8266-Builds |
| `tasm_mqttcon` | int | lesen | MQTT-Verbindungsstatus (1 = verbunden) |
| `tasm_teleperiod` | int | lesen/schreiben | Telemetrieperiode in Sekunden (10–3600, begrenzt) |
| `tasm_uptime` | int | lesen | Geräte-Betriebszeit in Sekunden |
| `tasm_heap` | int | lesen | Freier Heap-Speicher in Bytes |
| `tasm_power` | int | lesen/schreiben | Relais-Schaltzustand (Bitmaske, Schreiben schaltet Relais) |
| `tasm_dimmer` | int | lesen/schreiben | Dimmer-Pegel 0–100 (Schreiben sendet Dimmer-Befehl) |
| `tasm_temp` | float | lesen | Temperatur vom Tasmota-Sensor (globales `TempRead()`) |
| `tasm_hum` | float | lesen | Luftfeuchtigkeit vom Tasmota-Sensor (globales `HumRead()`) |
| `tasm_hour` | int | lesen | Aktuelle Stunde (0–23, von RTC) |
| `tasm_minute` | int | lesen | Aktuelle Minute (0–59, von RTC) |
| `tasm_second` | int | lesen | Aktuelle Sekunde (0–59, von RTC) |
| `tasm_year` | int | lesen | Aktuelles Jahr (z.B. 2026, von RTC) |
| `tasm_month` | int | lesen | Aktueller Monat (1–12, von RTC) |
| `tasm_day` | int | lesen | Tag des Monats (1–31, von RTC) |
| `tasm_wday` | int | lesen | Wochentag (1=So, 2=Mo, ... 7=Sa) |
| `tasm_cw` | int | lesen | ISO-Kalenderwoche (1–53) |
| `tasm_sunrise` | int | lesen | Sonnenaufgang, Minuten seit Mitternacht (erfordert USE_SUNRISE) |
| `tasm_sunset` | int | lesen | Sonnenuntergang, Minuten seit Mitternacht (erfordert USE_SUNRISE) |
| `tasm_time` | int | lesen | Aktuelle Uhrzeit, Minuten seit Mitternacht |
| `tasm_pheap` | int | lesen | Freier PSRAM-Speicher in Bytes (nur ESP32) |
| `tasm_smlj` | int | lesen/schreiben | SML-Optionsbits (erfordert USE_SML_M): 1 = auf TelePeriod veröffentlichen, 2 = obis_line_mode, 4 = eigene Web-Karte des SML-Treibers unterdrücken, 8 = jede Deskriptorzeile veröffentlichen, auch nie empfangene Register |
| `tasm_npwr` | int | lesen | Anzahl der Power-Geräte (Relais) |
| `tasm_rule` | int | lesen/schreiben | Rule1 aktiviert (Bit 0 von `Settings->rule_enabled`). Lesen liefert 0 oder 1. Schreiben: jeder Wert ungleich 0 aktiviert, 0 deaktiviert. Entspricht den Konsolen-Befehlen `Rule1 1` / `Rule1 0`. Hinweis: einige Tasmota-Subsysteme (z. B. SML-Deskriptoren) prüfen dieses Flag bei der Initialisierung und überspringen still wenn Rule1 deaktiviert ist — vor dem Start ggf. `tasm_rule = 1` setzen. |
| `tasm_lat` | float | lesen/schreiben | Geräte-Breitengrad in Dezimalgrad (z. B. 48.137). Backing: `Settings->latitude` (intern als int x 1.000.000 gespeichert). Wird von `tasm_sunrise` / `tasm_sunset` verwendet. |
| `tasm_lon` | float | lesen/schreiben | Geräte-Längengrad in Dezimalgrad (z. B. 11.575). Backing: `Settings->longitude`. |
| `tasm_maxblock` | int | lesen | Größter zusammenhängender freier Heap-Block in Bytes (nur ESP32) — zeigt Heap-Fragmentierung: freier Heap kann hoch sein, während `maxblock` niedrig ist |
| `tasm_frag` | int | lesen | Heap-Fragmentierung 0..100 % (nur ESP32) — abgeleitet aus `1 - maxblock/free_heap` |

### Indizierte Tasmota-Zustandsfunktionen

| Funktion | Beschreibung |
|----------|-------------|
| `int tasmPower(int index)` | Power-Zustand des Relais `index` (0-basiert). Gibt 0 oder 1 zurück |
| `int tasmSwitch(int index)` | Schalter-Zustand (0-basiert, Switch1 = Index 0). Gibt -1 bei ungültigem Index zurück |
| `int tasmCounter(int index)` | Impulszähler-Wert (0-basiert, Counter1 = Index 0). Erfordert USE_COUNTER |

### Tasmota String-Info

`int tasmInfo(int sel, char buf[])` — füllt `buf` mit einem Tasmota-Info-String. Gibt Stringlänge zurück.

| sel | Inhalt |
|-----|--------|
| 0 | MQTT-Topic |
| 1 | MAC-Adresse |
| 2 | Lokale IP-Adresse |
| 3 | Friendly Name |
| 4 | Device Name |
| 5 | MQTT Group-Topic |
| 6 | Reset-Grund (String) |

**Beispiel:**
```c
char topic[64];
tasmInfo(0, topic);    // MQTT-Topic holen
char ip[20];
tasmInfo(2, ip);       // lokale IP holen
```

### Verwendung

```c
// Systemzustand lesen
if (tasm_wifi) {
    printStr("WiFi connected\n");
}

// Sensorwerte lesen (float)
float t = tasm_temp;
float h = tasm_hum;

// Echtzeituhr lesen
int h = tasm_hour;       // 0–23
int m = tasm_minute;     // 0–59
int s = tasm_second;     // 0–59
int y = tasm_year;       // z.B. 2026
int mo = tasm_month;     // 1–12
int d = tasm_day;        // 1–31
int wd = tasm_wday;      // 1=So..7=Sa
int cw = tasm_cw;        // ISO-Kalenderwoche 1–53

// Sonnenauf-/untergangsautomatisierung
int now = tasm_time;     // Minuten seit Mitternacht
if (now > tasm_sunset || now < tasm_sunrise) {
    tasm_power = 1;      // Nacht — Licht einschalten
}

// Systemzustand schreiben
tasm_teleperiod = 60;    // Telemetrie auf 60 Sekunden setzen
tasm_power = 1;          // Relais EIN schalten
tasm_dimmer = 50;        // Dimmer auf 50% setzen
```

### Hinweise

- **Keine Deklaration nötig** — `tasm_*`-Namen werden vom Compiler automatisch erkannt
- **Kein globaler Slot belegt** — sie verbrauchen keinen globalen Variablenspeicher
- **Nur-Lesen-Erzwingung** — Schreiben auf Nur-Lesen-Variablen (z.B. `tasm_wifi = 1`) erzeugt einen Kompilierfehler
- **Float-Typinferenz** — `tasm_temp` und `tasm_hum` sind in Ausdrücken korrekt als `float` typisiert
- **Schreib-Seiteneffekte** — `tasm_power` führt den `Power`-Befehl aus, `tasm_dimmer` führt den `Dimmer`-Befehl aus, `tasm_teleperiod` aktualisiert Tasmota's Einstellungen direkt
- In der Browser-IDE geben alle Variablen simulierte Werte zurück

### Beispiel — Automatische Leistungssteuerung

```c
void EverySecond() {
    // Relais ausschalten wenn Temperatur zu hoch
    if (tasm_temp > 30.0) {
        tasm_power = 0;
    }

    // Per Web melden
    char buf[64];
    sprintf(buf, "{s}Temp{m}%.1f C{e}", tasm_temp);
    webSend(buf);
}

int main() {
    tasm_teleperiod = 30;  // schnelle Telemetrie zum Testen
    return 0;
}
```

---

## Arrays

### Deklaration & Initialisierung
```c
int data[10];                       // nicht initialisiert
int primes[5] = {2, 3, 5, 7, 11};  // mit Initialisierer
float values[3] = {1.5, 2.5};      // teilweise initialisiert
char name[32] = "TinyC";           // Zeichenketten-Initialisierung (null-terminiert)
char greeting[] = "Hello World";    // Groesse aus String abgeleitet (12)
int flags[] = {1, 0, 1, 1};        // Groesse aus Initialisierer abgeleitet (4)
```

Wenn die Größe weggelassen wird (`[]`), leitet der Compiler sie automatisch ab:
- **String-Initialisierer:** Größe = Stringlänge + 1 (für Null-Terminator)
- **Array-Initialisierer:** Größe = Anzahl der Elemente

### Zugriff
```c
int x = data[0];       // lesen
data[3] = 42;          // schreiben
data[i + 1] = data[i]; // berechneter Index
```

### Gültigkeitsbereich
- **Kleine Arrays (≤16 Elemente)** — inline im globalen Datenspeicher oder lokalen Rahmen (schneller Direktzugriff)
- **Große Arrays (>16 Elemente)** — automatisch auf dem VM-Heap allokiert

### Array-Speicher

Arrays mit bis zu 16 Elementen werden inline im globalen oder lokalen Rahmen gespeichert für schnellen Direktzugriff. Arrays mit mehr als 16 Elementen werden vom Compiler automatisch auf dem VM-Heap allokiert — keine spezielle Syntax nötig:

```c
int rgb[3];            // inline (3 ≤ 16) — schneller Direktzugriff
char buf[128];         // Heap (128 > 16) — automatische Allokation
float data[2000];      // Heap (2000 > 16)

int main() {
    rgb[0] = 255;       // direkter Rahmenzugriff
    buf[0] = 'H';       // Heap-Zugriff — gleiche Syntax
    data[1999] = 3.14;  // Heap-Zugriff
    return 0;
}
```

Sowohl Inline- als auch Heap-Arrays unterstützen alle gleichen Operationen: Elementzugriff, Zeichenkettenoperationen auf `char[]`, Übergabe an Funktionen usw.

### Gepackte Byte-Arrays — `byte[]` *(seit 1.6.56)*

Ein Array-Element belegt normalerweise einen ganzen **int32-Slot** — auch bei
`char[]`. Ein `char buf[2048]` kostet damit 8 KB VM-Speicher. Der Typ `byte`
(Alias `uint8_t`) liegt **gepackt**: ein Byte je Element, also `(n+3)/4` Slots.

```c
char cbuf[8192];   // 8192 Slots = 32 KB
byte bbuf[8192];   // 2048 Slots =  8 KB — gleiche Daten, ein Viertel Speicher
```

Am ESP32-C3 gemessen: derselbe Slot braucht **14.569 Byte** für `byte big[8192]`
gegenüber **39.145 Byte** für `char big[8192]`.

`byte[]` ist ein vollwertiger Ersatz für `char[]`:

* **Alle Zeichenketten-Funktionen** arbeiten damit — `strcpy`, `strcat`,
  `sprintf`, `strlen`, `strcmp`, `strFind`, `strReplace`, `strTrim`,
  `strToUpper`/`strToLower`, `strSub`, `strToken`,
  `strStartsWith`/`strEndsWith`/`strContains` sowie `%s`.
* **Alle byte-orientierten Syscalls** nehmen es direkt: Krypto (`sha256`, `md5`,
  `hmacSha256`, `aesEcb`, `aesCbc`), `hex2bin`/`bin2hex`/`base64Enc`, Datei-I/O,
  TCP/UDP, seriell, I2C und CAN.
* **`persist byte[]`** sichert die gepackten Slots.
* **Struct-Felder** packen ebenfalls: `struct { byte payload[512]; int len; }`.

Elementwerte sind vorzeichenlos `0..255`; ein größerer Wert wird auf sein
unterstes Byte gekappt (`b[0] = 300;` speichert 44), genau wie bei `char`.

> `byte` und `uint8_t` sind kontextabhängige **Typnamen**, keine reservierten
> Schlüsselwörter — eine vorhandene Variable namens `byte` funktioniert weiter.

**Datei-I/O weicht ab:** `fileReadBin`/`fileWriteBin` übertragen bei einem
`byte[]` **rohe Bytes** (ein Dateibyte je Element), nicht die 4-Byte-Little-Endian-
int32-Elemente wie bei `int[]`/`float[]`. Das Argument `count` ist dort eine
Byte-Anzahl.

**Heap-Grenzen:**

| Plattform | Max. Heap-Slots | Max. Handles |
|-----------|-----------------|--------------|
| ESP8266   | 2.048 (8 KB)    | 8            |
| ESP32 (inkl. S3/C3/C6/P4) | 16.384 (64 KB) | 128 |
| Browser (IDE-Simulator) | 16.384 (64 KB) | 32 |

Das sind Obergrenzen, keine Reservierungen: der Heap fängt klein an und wächst
in 1,5-fach-Schritten mit den Allokationen, und bei einem untätigen Programm
wird er wieder in Richtung seines jüngsten Höchststands geschrumpft. Den
aktuellen Stand liefert die JSON-Sensorausgabe als
`"TinyC":{…,"Heap":"belegt/Kapazitaet"}` — nur für Slot 0; die übrigen Slots
melden kein Heap-Feld, und `TinyCInfo` (das Statuszeilen auf der Hauptseite
einblendet) zeigt es ebenfalls nicht.

Auf dem ESP32 stammen beide Werte aus `TC_MAX_HEAP` und `TC_MAX_HEAP_HANDLES`,
die `user_config_override.h` anheben darf — genau deshalb warnt der Compiler
oberhalb von 16.384 Slots, statt abzubrechen.

⚠️ **Die Obergrenze ist selten das, woran es scheitert.** Jedes global
deklarierte Array wird beim Laden des Programms als EIN zusammenhängender
Block vorab geholt: drei `float[1441]`-Chart-Ringe brauchen also einen einzelnen
freien 17-KB-Block, nicht 17 KB freien Heap. Auf einem C3 mit laufendem WLAN und
TLS ist der größte freie Block ein Bruchteil der freien Summe, und ein
Ladefehler `heap alloc failed … not enough free heap` ist meist daran
gescheitert und nicht an den 64 KB. Die Ringpuffer zu packen ist die direkte
Antwort: ein `byte[]`-Ring verlangt ein Viertel des Blocks (siehe *Gepackte
Messwerte — ein Diagramm aus einem `byte[]`* bei `WebChart`).

### Gepackte 16-Bit-Arrays — `int16[]` / `uint16[]` *(seit ABI 27)*

`byte[]` spart das Vierfache, trägt aber nur acht Bit — genau deshalb gibt es
überhaupt `WebChartQ()`: ein Byte hält eine Temperatur in 0,5-K-Schritten,
nicht in Hundertsteln. `int16` liegt dazwischen und braucht **keine Umrechnung**:
die Hälfte des Speichers eines `int[]`, bei der vollen Auflösung fast jedes
Messwerts.

```c
int16  temp[1441];    // -32768 .. 32767   — 2,8 KB statt 5,6 KB
uint16 roh[512];      // 0 .. 65535        — ein Modbus-Register, ein roher ADC-Wert
short  s[10];         // Aliasname fuer int16   (ebenso int16_t)
ushort u[10];         // Aliasname fuer uint16  (ebenso uint16_t)
```

| Ring mit 1441 Werten | Speicher | Anteil an 64 KB Heap (drei Ringe) |
|---|---|---|
| `float[]` / `int[]` | 5,6 KB | 26,4 % |
| `int16[]` / `uint16[]` | 2,8 KB | 13,2 % |
| `byte[]` | 1,4 KB | 6,6 % |

Alles, was ein `int[]` kann, kann auch ein `int16[]`: lokal, global, im Heap
(über 16 Elemente), als Strukturfeld, als Funktionsparameter, `persist`.

```c
struct Kanal {
    int    stempel;
    int16  wert[6];       // 3 Slots statt 6
    byte   flagge[4];     // 1 Slot
};

int summe(int16 a[], int n) { … }    // die Referenz traegt die Elementbreite mit
persist int16 ring[1441];
```

* **`WebChart`** liest beide direkt. `WebChartQ()` bleibt kombinierbar (etwa
  `WebChartQ(0.01, 0)` für Hundertstel), ist aber nicht mehr nötig, damit das
  Diagramm überhaupt lesbar wird.
* **`sortArray`** sortiert in der Elementbreite des Arrays.
* Die **Zeichenkettenfamilie** ist bewusst NICHT 16-bit-bewusst — 16 Bit ist ein
  Zahlentyp. Für Text nimmt man `byte[]`.

⚠️ **Ein Skalar ist kein 16-Bit-Wert.** `int16 x;` belegt einen vollen Slot und
rechnet in 32 Bit, genau wie ein skalares `char` in TinyC seit jeher — die
Packung ist eine Eigenschaft des ARRAYS. Wer abschneiden will, schreibt es hin
(`x = w & 0xFFFF;`). `sizeof(int16)` ist deshalb 1, in Slots.

⚠️ Braucht **Firmware-ABI 27**. Der Compiler stempelt die Anforderung auf jedes
`.tcb`, das ein gepacktes 16-Bit-Array anfasst; ältere Firmware weist es beim
Laden ab, statt mitten in der Schleife an einem unbekannten Opcode zu sterben.

> Wie `byte` sind das kontextabhängige **Typnamen**, keine Schlüsselwörter —
> eine vorhandene Variable namens `short` funktioniert weiter.

Siehe `docs/INT16_ARRAYS.md` und `examples/int16_array_suite.tc`.

### 2D-Arrays *(seit 1.3.38)*

Zweidimensionale Arrays für `char`, `int` und `float` arbeiten wie in
Standard-C, mit zeilenweiser flacher Speicherung im Heap:

```c
char names[7][16];           //   7 Zeilen × 16 Spalten   (char  → Heap)
int  ltab[5][4];             //   5 Zeilen ×  4 Spalten   (int   → Heap)
float coef[3][2];            //   3 Zeilen ×  2 Spalten   (float → Heap)

int main() {
    // Element-Zugriff
    ltab[2][3] = 42;
    int v = ltab[r][c];
    float k = coef[i][j];

    // String-Operationen auf Char-Zeilen
    strcpy(names[0], "Sonntag");
    strcat(names[1], " ergaenzt");
    int eq = strcmp(names[0], names[1]);

    // Zeile an eine Funktion uebergeben, die ein 1D-Array erwartet
    show_row_int(ltab[3], 4);
    show_row_str(names[i]);

    // sprintf %s mit einer 2D-Char-Zeile (konstanter oder variabler Index)
    char buf[64];
    sprintf(buf, "name=%s laenge=%d", names[i], strlen(names[i]));
    return 0;
}

void show_row_int(int row[], int n) { /* row ist die i-te Zeile des Aufrufers */ }
void show_row_str(char s[])         { addLog(s); }
```

**Speicher & Grenzen:**

- Gesamte flache Größe = `Zeilen × Spalten`. Unterliegt denselben Heap-
  Obergrenzen wie 1D-Arrays in der obigen Tabelle. `char buf[8][32]` =
  256 Elemente (Heap).
- **Zeilenreferenzen erfordern Heap-Speicherung.** Automatische
  Heap-Promotion erfolgt bei >16 Gesamtelementen (die übliche 1D-
  Schwelle), also qualifiziert sich praktisch jede 2D-Größe. Wer ein
  winziges 2D wie `char buf[2][3]` (= 6 Elemente, bleibt inline)
  schreibt und `func(buf[0])` versucht, bekommt vom Compiler eine
  klare Fehlermeldung — Array vergrößern oder Zeile manuell zusammen-
  setzen.
- **`buf` (ohne Index)** an eine Funktion übergeben, die ein Array
  dieses Typs erwartet, wird als gesamter flacher Datenblock behandelt
  (Länge `Zeilen × Spalten`).
- **`buf[i]` (ein Index)** an eine Funktion übergeben, die ein 1D-
  Array erwartet, ist die i-te Zeile (Länge `Spalten`).
- **`buf[i][j]`** ist ein einzelnes Element.

**Einschränkungen:**

- 3D und höhere Dimensionen werden nicht unterstützt. Für die
  wenigen Fälle, die das brauchen, manuelle Stride-Arithmetik mit
  einem 2D-Array verwenden.
- Gemischte Typen-Promotion in 2D-Elementausdrücken folgt denselben
  Regeln wie 1D — int↔float-Konvertierung erfolgt automatisch.
- Initialisierungs-Literale für 2D werden noch nicht akzeptiert
  (`int m[2][3] = {{1,2,3},{4,5,6}};` wirft derzeit einen Fehler).
  In `main()` per Schleife oder Element-für-Element initialisieren.

**Intern:** die Laufzeit ist unverändert — der Compiler flacht
`buf[i][j]` zu `buf[i*cols + j]` an den vorhandenen 1D-Heap-Array-
Opcodes ab und emittiert in Zeilenübergabe-Kontexten eine offset-
behaftete Referenz (`ADDR_HEAP_OFF`) für `buf[i]`. 2D ist also rein
eine ergonomische Schicht über dem 1D-Heap; keine neuen VM-Features.

---

## Structs *(seit 1.4.0)*

Structs sind Verbunde — zusammengesetzte Werte, die benannte Felder gruppieren.
TinyC-Structs folgen der C-Semantik **by value**: Das Kopieren eines Structs
kopiert alle Felder, und die Übergabe an eine Funktion gibt der aufgerufenen
Funktion eine eigene Kopie.

### Definition

```c
struct Point {
    int x;
    int y;
}

struct WriteLog {
    int  addr;
    int  val;
    int  ms;
    char src;
}

struct Sample {
    int   duration_ms;
    float ratio;
    char  label[16];          // char-Array-Feld
}

struct Rect {
    Point tl;                 // verschachteltes Struct-Feld
    Point br;
}
```

- Das Schlüsselwort `struct` leitet eine Typdefinition ein.
- Feldtypen: `int`, `float`, `char`, `byte`, eindimensionale Arrays fester
  Größe davon, oder weiter oben in der Datei definierte Struct-Typen.
- Das Semikolon nach `}` ist optional.

### Variablen und Zugriff

```c
Point p;                       // lokal, mit Null initialisiert
Point q = {3, 4};              // Positions-Initialisierer
Point arr[5];                  // Array von Structs
WriteLog g_w;                  // global

p.x = 10;
int v = p.y;
arr[i].x = i * 10;
g_w.src = 'O';
strcpy(g_w_or_other.label, "boost");

// Verschachtelt
Rect r;
r.tl.x = 0;
r.br.y = 200;
```

Das Schlüsselwort `struct` kann bei der Deklaration einer Variablen eines
bereits definierten Typs entfallen (`Point p;` entspricht `struct Point p;`).

### Zuweisung ganzer Structs

```c
Point a; a.x = 5; a.y = 7;
Point b;
b = a;                         // Feld-fuer-Feld-Kopie

WriteLog ev;
ev.addr = 0x40; /* usw. */
wlog[i] = ev;                  // Variable → Array-Element

WriteLog x;
x = wlog[3];                   // Array-Element → Variable
```

Der Compiler rollt die Kopie zur Übersetzungszeit aus (ein `LOAD`/`STORE`-Paar
je Slot). Für ein WriteLog mit 4 Slots: 8 Operationen plus ein Zwischenwert
für die Offset-/Wert-Reihenfolge. Keine neuen VM-Opcodes nötig.

### Funktionen

Structs werden **als Wert** übergeben — die aufgerufene Funktion erhält eine
eigene Kopie. Änderungen an einem Struct-Parameter wirken **nicht** auf den
Aufrufer zurück.

```c
void log_write(WriteLog w) {
    char m[80];
    sprintf(m, "[%d] addr=%d val=%d", w.ms, w.addr, w.val);
    addLog(m);
}

log_write(wlog[5]);            // uebergibt eine Kopie
```

Auch die Rückgabe eines Structs funktioniert — die aufgerufene Funktion legt
alle Feldwerte ab, und der Initialisierer der lokalen Deklaration beim Aufrufer
holt sie über einen Zwischenslot je Funktion wieder herunter:

```c
WriteLog make_obs(int addr, int val) {
    WriteLog w;
    w.addr = addr;
    w.val  = val;
    w.ms   = millis();
    w.src  = 'O';
    return w;
}

WriteLog x = make_obs(0x40, 0xFF00);
```

### `sizeof(StructTag)`

Liefert die Slot-Anzahl zur Übersetzungszeit:

```c
int n = sizeof(Point);          // 2
int m = sizeof(Sample);         // 18  (1 + 1 + 16)
int r = sizeof(Rect);           // 4   (2× Point = 2+2)
```

`sizeof(int)` / `sizeof(float)` / `sizeof(char)` liefern 1 (die Slot-Anzahl in
TinyCs int32-Modell). Hinweis: `sizeof(int)` verlangt das Schlüsselwort `int`,
das der Parser nur an dieser Stelle akzeptiert.

### Speicher & Layout

Jedes Feld belegt eine feste Anzahl int32-Slots:

| Feldtyp               | Slots                                    |
| --------------------- | ---------------------------------------- |
| `int`, `char`, `bool` | 1                                        |
| `float`               | 1                                        |
| `int arr[N]`          | N                                        |
| `char name[N]`        | N (ein Byte je Slot, untere 8 Bit)       |
| `byte b[N]`           | (N+3)/4 — gepackt, 1 Byte je Element     |
| `float ys[N]`         | N                                        |
| Verschachteltes Struct| Slot-Anzahl des inneren Structs          |

Gesamt-Slots eines Structs = Summe aller Feld-Slots. Verschachtelte Structs
werden flachgezogen — ein `Rect` aus zwei `Point` (je 2 Slots) hat insgesamt
4 Slots, wobei `br.x` auf Offset 2 liegt.

Die Heap-Verlagerung folgt den üblichen TinyC-Regeln: ein einzelner Struct-Wert
mit ≤16 Slots liegt im Rahmen bzw. in den Globals; jedes Struct-Array mit
insgesamt >16 Slots wandert automatisch auf den Heap (also praktisch alle
Struct-Arrays).

### Persist (dauerhafte Globals)

`persist WriteLog wlog[16];` funktioniert — die Slot-Anzahl geht in den
Persist-Hash ein, das Hinzufügen oder Entfernen von Feldern macht die
`.pvs`-Datei also ungültig.

**Einschränkung:** Der v1-Hash enthält **nicht** die Liste der Feldnamen. Ein
stilles **Umsortieren** der Felder einer Struct-Deklaration bei bereits
vorhandenen Persist-Daten macht die Datei daher nicht ungültig — das neue
Layout liest die alten Daten mit verschobenen Offsets. Abhilfe: ein Dummy-Feld
hinzufügen und wieder entfernen (das ändert den Hash), oder `<name>.pvs`
von Hand löschen. Ein künftiges v2 wird die Feldnamen in den Hash aufnehmen.

### In v1 nicht erlaubt

Jeder Fall erzeugt eine klare Fehlermeldung beim Übersetzen:

- `struct Node { Node next; }` — selbstbezügliche Structs brauchen Zeiger.
- `struct B { struct B child; }` — dasselbe (Rekursion ohne Zeiger).
- `struct S { int grid[3][3]; }` — 2D-Array-Felder. Flachziehen oder ein
  Struct verschachteln.
- `if (a == b)` für zwei Structs — Gleichheit ist nicht umgesetzt; Felder
  einzeln vergleichen.
- `Foo a = { .x = 1, .y = 2 };` — benannte Initialisierer (stattdessen
  positionsbezogen `{1, 2}`).

### Beispiel aus der Praxis

Das klassische Muster „Ringpuffer aus Datensätzen":

```c
struct WriteEvent {
    int  addr;
    int  val;
    int  ms;
    char src;
}

WriteEvent wlog[16];
int        wlog_pos   = 0;
int        wlog_count = 0;

void wlog_push(int addr, int val, char src) {
    WriteEvent ev;
    ev.addr = addr;
    ev.val  = val;
    ev.ms   = millis();
    ev.src  = src;
    wlog[wlog_pos] = ev;          // eine einzige Struct-Kopie
    wlog_pos = (wlog_pos + 1) % 16;
    if (wlog_count < 16) wlog_count = wlog_count + 1;
}
```

Verglichen mit dem Idiom vor 1.4 (4 parallele Arrays und 4 Schreibzugriffe je
Aufrufstelle) beseitigen Structs eine ganze Fehlerklasse — „die Arrays sind aus
dem Tritt geraten" — vollständig. Das vollständige Muster samt einem Beispiel
mit verschachtelten Structs steht in `examples/structs_demo.tc`.

---

## Funktionszeiger *(seit 1.4.1)*

Ein Funktionszeiger hält die Bytecode-Adresse einer Funktion. Er wird wie ein
`int`-großer Wert gespeichert, übergeben und kopiert, aber mit derselben
Syntax wie ein normaler Funktionsaufruf aufgerufen.

### Einen Funktionszeiger-Typ deklarieren

Funktionszeiger-Typen **müssen** über `typedef` eingeführt werden. Die
Inline-Schreibweise `void (*p)(int);` gibt es in v1 nicht.

```c
typedef int  (*int_op)(int, int);              // Signatur: int(int, int)
typedef void (*greet_fn)(char who[]);          // Signatur: void(char[])
typedef int  (*cmp_fn)(char a[], char b[]);
```

Die typedef-Syntax ist identisch zu C: `typedef <RueckgabeTyp> (*<Alias>)(<Parameter>);`.

### Variablen, Zuweisung, Aufruf

```c
int my_add(int a, int b) { return a + b; }
int my_mul(int a, int b) { return a * b; }

int_op op;
op = my_add;            // Zuweisung ueber den blossen Funktionsnamen (kein `&`)
int s = op(3, 4);       // s = 7

op = my_mul;            // Neuzuweisung; nur bei gleicher Signatur
int p = op(3, 4);       // p = 12
```

Drei Dinge sind wichtig:

1. **Der bloße Funktionsname** ist die Adresse — es gibt keine `&fn`-Syntax.
   `op = &my_add` wäre ein Parser-Fehler. Einfach `op = my_add`.
2. **Neuzuweisung ist erlaubt**, solange die Signatur der neuen Funktion zum
   typedef passt. Der Compiler prüft das derzeit **nicht**, falsche Signaturen
   scheitern also zur Laufzeit auf unvorhersehbare Weise.
3. **Vorwärtsreferenzen funktionieren** — man darf eine Funktion zuweisen oder
   aufrufen, die erst später im Quelltext definiert wird. Die Adressen werden
   nach dem Funktions-Übersetzungslauf nachgetragen.

### Als Funktionsparameter

```c
int run_op(int_op f, int a, int b) {
    return f(a, b);
}

int s = run_op(my_add, 10, 20);   // 30
int p = run_op(my_mul, 10, 20);   // 200
```

Den bloßen Namen übergeben; die aufgerufene Funktion erhält eine lokale
Variable mit dem Adresswert.

### Als globale Variable

```c
greet_fn g_handler;

void hello(char who[]) {
    char m[64];
    sprintf(m, "Hello, %s!", who);
    addLog(m);
}

int main() {
    g_handler = hello;
    g_handler("world");
    return 0;
}
```

### Sprungtabellen (der eigentliche Anwendungsfall)

Das Muster, das dieses Merkmal motiviert hat — saubere Kommandoverteilung:

```c
typedef void (*cmd_handler)(char args[]);

void do_on(char args[])  { addLog("ON");  /* ... */ }
void do_off(char args[]) { addLog("OFF"); /* ... */ }
void do_set(char args[]) { addLog("SET"); /* ... */ }

struct CmdEntry {
    char         name[12];
    cmd_handler  handler;
}
CmdEntry cmds[3];

int main() {
    strcpy(cmds[0].name, "ON");   cmds[0].handler = do_on;
    strcpy(cmds[1].name, "OFF");  cmds[1].handler = do_off;
    strcpy(cmds[2].name, "SET");  cmds[2].handler = do_set;
    return 0;
}

void Command(char cmd[]) {
    for (int i = 0; i < 3; i = i + 1) {
        if (strcmp(cmd, cmds[i].name) == 0) {
            cmds[i].handler(cmd);
            responseCmnd("ok");
            return;
        }
    }
    responseCmnd("unknown");
}
```

*(Funktionszeiger-Felder in Structs funktionieren ab 1.4.2 — die Aufrufstelle
`cmds[i].handler(args)` läuft korrekt über `OP_CALL_INDIRECT`.)*

### Wie es funktioniert

Ein Funktionszeiger-Wert ist schlicht die Bytecode-Adresse der Funktion
(16 Bit, passt in ein `int`). Der Compiler erzeugt:

- **Adresse von**: `op = my_add;` → `PUSH_I32 <addr>; STORE_LOCAL/GLOBAL`. Das
  4-Byte-int32 hält die Adresse in seinen unteren 16 Bit.
- **Indirekter Aufruf**: `op(args)` → Argumente ablegen, Wert der Variablen
  ablegen (`LOAD_LOCAL`/`LOAD_GLOBAL`), dann `OP_CALL_INDIRECT` (0x56). Dieser
  Opcode holt die Adresse vom Stapel, richtet einen Rahmen ein und springt —
  dieselbe Semantik wie `OP_CALL`, nur ohne den im Bytecode eingebetteten
  Operanden.

Der Rahmenaufbau ist identisch zum direkten Aufruf, daher behandeln die
vorhandenen `RET` / `RET_VAL` die Rückkehr unverändert.

### Nicht in v1 enthalten

| Merkmal                                       | Stand |
|-----------------------------------------------|-------|
| Funktionszeiger als Struct-Felder             | ✅ seit 1.4.2 |
| Inline `void (*p)(int)` ohne typedef          | nicht in v1 |
| `&fn` (ausdrückliche Adressbildung)          | nicht in v1 (bloßes `fn` nutzen) |
| Vergleich `fn1 == fn2`                        | nicht in v1 |
| Rückgabe eines Funktionszeigers              | nicht in v1 |
| Anonyme Funktionsliterale (Lambdas)           | nie (kein Closure-Mechanismus) |
| Signaturprüfung bei der Zuweisung            | nicht in v1 (still zur Übersetzungszeit) |

---

## Referenzparameter *(seit 1.4.3)*

Funktionsparameter, die mit einem `&` nach dem Typ deklariert sind, werden
**per Referenz übergeben** — Lese- und Schreibzugriffe der aufgerufenen
Funktion gehen direkt auf die Variable des Aufrufers. Änderungen sind nach
der Rückkehr sichtbar.

### Syntax

```c
void swap(int& a, int& b) {
    int tmp = a;
    a = b;
    b = tmp;
}

int x = 5;
int y = 7;
swap(x, y);
// x ist jetzt 7, y ist jetzt 5
```

Das `&` steht nach dem Typ, vor dem Parameternamen — dieselbe Syntax wie C++.

### Anwendungsfälle

**Parser mit mehreren Ausgaben** — mehrere Werte zurückgeben, ohne sie in ein
Array zu packen:

```c
void parse_pair(int input, int& low, int& high) {
    low  = input & 0xFF;
    high = (input >> 8) & 0xFF;
}

int lo = 0;
int hi = 0;
parse_pair(0xABCD, lo, hi);
// lo == 0xCD, hi == 0xAB
```

**Änderung an Ort und Stelle mit Verbundoperatoren**:

```c
void inc_by(int& n, int amount) {
    n += amount;          // Verbundzuweisung auf einem Referenzparameter geht
}

int counter = 10;
inc_by(counter, 5);
inc_by(counter, 5);
inc_by(counter, 5);
// counter == 25
```

**Globals als Referenzargumente** — sicheres Muster für Summierer:

```c
int g_count = 0;
int g_total = 0;

void accumulate(int& count, int& total, int sample) {
    count += 1;
    total += sample;
}

accumulate(g_count, g_total, 100);
accumulate(g_count, g_total, 200);
// g_count == 2, g_total == 300
```

### Was als Referenzargument übergeben werden darf

Der Argumentausdruck muss ein **einfacher Variablenname** sein — lokal oder
global. Alles andere erzeugt einen klaren Übersetzungsfehler:

| Ausdruck                                  | Erlaubt? |
| ----------------------------------------- | -------- |
| `swap(x, y)` — Lokale                     | ✅       |
| `swap(g_count, g_total)` — Globals        | ✅       |
| `swap(g_count, x)` — gemischt             | ✅       |
| `swap(arr[i], y)` — Array-Element         | ❌ (in v1 noch nicht) |
| `swap(obj.field, y)` — Struct-Feld        | ❌ (in v1 noch nicht) |
| `swap(some_int_array, y)` — int[]-Variable| ❌ (Heap-Arrays in v1 nicht erlaubt) |

Für Array-Elemente und Struct-Felder muss man derzeit in eine lokale
Zwischenvariable kopieren, diese übergeben und zurückkopieren. Ein künftiges
v2 wird diese Einschränkung aufheben.

### Typverträglichkeit

Der deklarierte Typ des Referenzparameters muss zum Typ des Arguments passen.
Der Compiler erzwingt das derzeit nicht streng — wer `float` an ein `int&`
übergibt, riskiert eine stille Fehlübersetzung. Einschränkung von v1.

### Und Arrays?

Array-Parameter (`int arr[]`, `char buf[]`) werden in TinyC ohnehin schon per
Referenz übergeben — so war es immer. Das neue `&` ist ausdrücklich für
**Skalare** gedacht (int, float, char). Für ein Array einfach weiterhin
`int arr[]` schreiben.

### Wie es funktioniert (ohne neue VM-Opcodes)

Die Umsetzung nutzt die vorhandene Referenz-Kodierung wieder:

- Der Aufrufer erzeugt `ADDR_LOCAL <slot>` (oder `ADDR_GLOBAL <gindex>`) —
  das legt einen kodierten Referenzwert auf den Stapel.
- Die aufgerufene Funktion speichert die kodierte Referenz in einer lokalen
  Variablen mit einem internen `isScalarRef`-Merker.
- Im Rumpf übersetzt sich das Lesen des Referenzparameters zu
  `PUSH_I8 0; LOAD_REF_ARR <slot>` (Index 0 der referenzierten Variablen lesen).
  Das Schreiben zu `PUSH_I8 0; <Wert>; STORE_REF_ARR <slot>`.

Skalare Referenzen sind gedanklich „Array-Referenzen, die immer auf Index 0
zugreifen" — deshalb waren keine neuen Opcodes nötig; Array-Referenzen kennt
TinyC seit dem ersten Tag.

### Nicht in v1 enthalten

| Merkmal                                     | Stand |
| ------------------------------------------- | ----- |
| `int&` / `float&` / `char&`                 | ✅ seit 1.4.3 |
| `swap(arr[i], y)` (Array-Element als Referenz) | nicht in v1 |
| `swap(obj.field, y)` (Struct-Feld als Referenz) | nicht in v1 |
| Heap-Array-Variable als Referenzargument    | nicht in v1 |
| Erkennung unpassender Signaturen            | nicht in v1 |
| Referenz auf ein Struct (`Point& p`)        | nicht in v1 (`Point` als Wert oder `Point arr[]` nutzen) |

---

## Zeichenketten

Zeichenketten in TinyC sind `char`-Arrays mit Null-Terminierung.

### Deklaration
```c
char greeting[32] = "Hello";
char buffer[64];    // nicht initialisierter Puffer
```

### Zeichenkettenzuweisung & Verkettung mit `+`

Die Operatoren `=` und `+=` funktionieren mit `char[]`-Variablen für intuitive Zeichenkettenverarbeitung:

```c
char buf[64];
char name[16] = "World";

// Zeichenketten-Literal oder char-Array zuweisen
buf = "Hello";          // entspricht strcpy(buf, "Hello")
buf = name;             // entspricht strcpy(buf, name)

// Mit += anfuegen
buf += " ";             // entspricht strcat(buf, " ")
buf += name;            // entspricht strcat(buf, name)

// Mit + verketten
buf = buf + "!";        // entspricht strcat(buf, "!")
buf = buf + name;       // entspricht strcat(buf, name)
```

**Hinweis:** Der `+`-Operator funktioniert nur, wenn die linke Seite von `=` dieselbe Variable wie die linke Seite von `+` ist (d.h. `buf = buf + ...`). Variablenüberschreitende Verkettung wie `a = b + c` wird nicht unterstützt — verwenden Sie dafür `strcpy` + `strcat`.

**String-Ternary:** Ein Ternary mit String-Zweigen (Literale und/oder `char[]`) ist direkt als String-Argument verwendbar — die Bedingung wählt zur Laufzeit den Zweig (kein Kopieren):

```c
addLog("Relais %s", on ? "EIN" : "AUS");
sprintf(buf, "modus=%s", autom ? "AUTO" : name);   // Literal- oder char[]-Zweig
strcpy(dst, ok ? "ja" : "nein");
```

Früher ergab das den Fehler *"String functions require array variable, not expression"* und erforderte eine Hilfsvariable (`char w[4]; if (on) strcpy(w,"EIN"); …`) — dieser Umweg entfällt jetzt.

### Eingebaute Zeichenketten-Funktionen
```c
int len = strlen(greeting);             // Laenge (ohne \0)
strcpy(buffer, greeting);               // Array in Array kopieren
strcpy(buffer, "World");                // Literal in Array kopieren
strcat(buffer, greeting);               // Array anfuegen
strcat(buffer, "!");                    // Literal anfuegen
int cmp = strcmp(greeting, buffer);     // Vergleich: -1, 0 oder 1
printString(greeting);                  // Zeichenkette ausgeben
```

### Formatierte Zeichenkettenausgabe (sprintf)

`sprintf` unterstützt mehrere Werte in einem einzigen Aufruf. Der Compiler erkennt den Typ jedes Wertes automatisch:

```c
char buf[128];
int id = 1;
float temp = 23.5;
char name[] = "sensor";

// Mehrere Werte in einem Aufruf:
sprintf(buf, "id=%d temp=%.1f name=%s", id, temp, name);
// buf = "id=1 temp=23.5 name=sensor"

// Einzelner Wert wie bisher:
sprintf(buf, "x = %d", 42);              // "x = 42"
sprintf(buf, "pi = %.2f", 3.14);         // "pi = 3.14"
```

### Mehrteilige Zeichenketten erstellen (sprintfAppend)

Verwenden Sie `sprintfAppend`, um Werte an eine bestehende Zeichenkette anzuhängen:

```c
char report[128];
sprintf(report, "Sensor %d", 1);               // "Sensor 1"
sprintfAppend(report, " val=%.1f", 3.14);      // "Sensor 1 val=3.1"
printString(report);
```

| Funktion | Beschreibung |
|----------|-------------|
| `sprintf(char dst[], "fmt", val, ...)` | Wert(e) in dst formatieren (überschreibt). Typ wird automatisch erkannt. |
| `sprintfAppend(char dst[], "fmt", val, ...)` | Wert(e) formatieren und an dst anfügen. Typ wird automatisch erkannt. |

> **Alte Varianten:** `sprintfInt`, `sprintfFloat`, `sprintfStr`, `sprintfAppendInt`, `sprintfAppendFloat`, `sprintfAppendStr` funktionieren weiterhin.

### Variadisches addLog

`addLog` akzeptiert dieselbe `printf`-Format-Notation wie `sprintf` direkt —
für einmalige Log-Zeilen wird kein Scratch-Puffer mehr gebraucht:

```c
addLog("boot ok");                                  // String-Literal (am guenstigsten)
addLog("counter=%d", counter);                      // einzelner int
addLog("id=%d temp=%.1f name=%s", id, temp, name);  // mehrere Werte
```

Intern routet der Compiler den variadischen Aufruf durch dieselbe
`sprintf`-Maschinerie, formatiert in einen Stack-Puffer und ruft dann den
`AddLog`-Syscall auf `LOG_LEVEL_INFO` auf. Diese Form ist dem
`sprintf(buf, ...); addLog(buf);`-Pattern vorzuziehen wann immer die formatierte
Zeichenkette nur einmal benötigt wird — kürzer und ohne explizite
Puffer-Deklaration.

`addLogLevel(level, "fmt", val, ...)` ist die Variante mit wählbarem Level
(`1=ERROR / 2=INFO / 3=DEBUG / 4=DEBUG_MORE`).

**Format-Spezifikatoren:** `%d` (int), `%f` `%.2f` `%e` `%g` (float), `%s` (Zeichenkette).

### Zeichenkettenmanipulation

```c
char src[64] = "hello,world,test";
char dst[32];

// N-tes Token (1-basiert) nach Trennzeichen extrahieren
int len = strToken(dst, src, ',', 2);  // dst = "world", len = 5

// Teilzeichenkette (0-basierte Position, Laenge)
strSub(dst, src, 6, 5);               // dst = "world"
strSub(dst, src, -4, 4);              // dst = "test" (negativ = vom Ende)

// Teilzeichenketten-Position finden (-1 wenn nicht gefunden)
int pos = strFind(src, "world");       // pos = 6
int no = strFind(src, "xyz");          // no = -1
```

| Funktion | Beschreibung |
|----------|-------------|
| `strToken(char dst[], char src[], int delim, int n)` | N-tes Token (1-basiert) durch Trennzeichen `delim` in dst kopieren. Gibt die Token-Länge zurück. |
| `strSub(char dst[], char src[], int pos, int len)` | `len` Zeichen ab `pos` (0-basiert, negativ=vom Ende) in dst kopieren. `len=0` kopiert bis zum Ende der Zeichenkette. Gibt die tatsächliche Länge zurück. |
| `strFind(char haystack[], char needle[])` | Erstes Vorkommen von needle in haystack finden. Gibt die Position (0-basiert) oder -1 zurück, wenn nicht gefunden. |
| `int strToInt(char str[])` | String in Integer umwandeln (wie `atoi`) |
| `float strToFloat(char str[])` | String in Float umwandeln (wie `atof`) |

### Array-Sortierung

| Funktion | Beschreibung |
|----------|-------------|
| `sortArray(int arr[], int count, int flags)` | Array sortieren. `flags`: 0=int aufsteigend, 1=float aufsteigend, 2=int absteigend, 3=float absteigend |
| `arrayFill(int arr[], int value, int count)` | Erste `count` Elemente mit `value` füllen |
| `arrayCopy(int dst[], int src[], int count)` | `count` Elemente von `src` nach `dst` kopieren |
| `int smlCopy(int arr[], int count)` | SML-Decoderwerte in Float-Array kopieren. Gibt Anzahl zurück (erfordert USE_SML_M) |

### Zeichenzugriff
```c
char ch = greeting[0];     // lesen: 'H'
greeting[0] = 'h';         // schreiben: jetzt "hello"
```

### Escape-Sequenzen in Zeichenketten
| Escape | Zeichen          |
|--------|------------------|
| `\n`   | Zeilenumbruch    |
| `\t`   | Tabulator        |
| `\r`   | Wagenrücklauf   |
| `\\`   | Backslash        |
| `\"`   | Anführungszeichen |
| `\'`   | Einfaches Anführungszeichen |
| `\0`   | Null-Terminator  |

---

## Präprozessor

### #define — Kompilierzeit-Konstanten

Einfache Kompilierzeit-Konstanten (keine Makro-Expansion):
```c
#define LED_PIN 5
#define MAX_SIZE 100
#define PI 3.14
#define DOUBLE_PI (PI * 2)
```

**Eigenschaften:**
- Der Wert muss ein konstanter Ausdruck sein
- Unterstützt Arithmetik mit anderen `#define`-Werten: `+`, `-`, `*`, `/`
- Verwendet für Array-Größen, Funktionsargumente usw.
- Gültigkeitsbereich: gesamtes Programm
- Wertlose Definitionen für Bedingungen erlaubt: `#define ESP32`

### `#include "filename.tc"`

Fügt eine andere `.tc`-Datei zur Compile-Zeit ein (Text-Paste vor der
Präprozessor-Verarbeitung). Wird genutzt, um Helfer zwischen Skripten zu
teilen:

```c
// in sml_chart_pv.tc
#include "sml_chart_common.tc"      // gemeinsame Chart-Infrastruktur einziehen
#include "sml_chart_pv_common.tc"   // PV-spezifische Helfer einziehen
```

**Wie es funktioniert:**
- Die IDE lädt jede `#include`-Datei aus dem Projekt (bzw. aus dem Geräte-
  Dateisystem beim Aufruf via `/cedit`), splittet sie textuell an der
  Direktiven-Position ein und fährt dann mit `#define` / `#ifdef` / Lexer /
  Codegen fort.
- Verschachtelte `#include`-Ketten werden rekursiv aufgelöst. Bereits
  inkludierte Dateien werden gemerkt, damit `#include`-Zyklen den Compile
  nicht aufhängen.
- Der resultierende `.tcb`-Bytecode enthält alles inline — keine
  Laufzeit-Auflösung. Umbenennen oder Löschen einer Header-Datei nach
  dem Compile beeinflusst ein Gerät, das die fertige `.tcb` läuft, nicht.

**Pfade:**
- `#include "foo.tc"` und `#include "/foo.tc"` funktionieren beide — das
  führende `/` ist toleriert. Auflösung ist projekt-relativ (IDE) bzw.
  geräte-FS-relativ (`/cedit`).

### Funktionsähnliche Makros

Parametrisierte Makros führen Textersetzung vor der Kompilierung durch:

```c
#define LOG(A) addLog(A)
#define CLAMP(V, MX) min(max(V, 0), MX)
#define SQUARE(X) (X * X)
```

**Verwendung:**
```c
LOG("sensor init");          // -> addLog("sensor init")
int v = CLAMP(reading, 100); // -> int v = min(max(reading, 0), 100)
int s = SQUARE(5);           // -> int s = (5 * 5)
```

**Eigenschaften:**
- Parameter werden durch Ganzwort-Abgleich ersetzt (ersetzt keine Teilbezeichner)
- Verschachtelte Klammern in Argumenten werden korrekt behandelt: `LOG(foo(1,2))` funktioniert
- Zeichenketten-Literal-Argumente bleiben erhalten: `LOG("hello, world")` — das Komma innerhalb der Anführungszeichen wird nicht als Argumenttrenner behandelt
- Verschachtelte Makro-Expansion: Makros im expandierten Rumpf werden expandiert (bis zu 10 Iterationen)
- Mehrere Parameter unterstützt: `#define ADD(A, B) (A + B)`

**Makros mit leerem Rumpf — Debug-Entfernung:**
```c
#define DBG(M)              // leerer Rumpf — kein Ersetzungstext

DBG("checkpoint 1");        // -> vollstaendig entfernt (einschliesslich Semikolon)
int x = 42;                 // diese Zeile bleibt unberuehrt
```

Makros mit leerem Rumpf entfernen den gesamten Aufruf einschließlich des abschließenden Semikolons. Dies ist nützlich zum Entfernen von Debug-Aufrufen in Produktionsversionen:

```c
#ifdef DEBUG
  #define DBG(M) addLog(M)
#else
  #define DBG(M)
#endif

DBG("init done");  // loggt im Debug, entfernt im Release
```

### Bedingte Kompilierung

```c
#define ESP32
#define USE_SENSOR

#ifdef ESP32
  int pin = 8;       // eingeschlossen — ESP32 ist definiert
#else
  int pin = 2;       // ausgeschlossen
#endif

#ifndef USE_DISPLAY
  // eingeschlossen — USE_DISPLAY ist nicht definiert
#endif
```

| Direktive               | Beschreibung                                          |
|-------------------------|-------------------------------------------------------|
| `#define NAME`          | Einen Namen definieren (ohne Wert, für Bedingungen)  |
| `#define NAME value`    | Einen Namen mit einem konstanten Wert definieren      |
| `#define NAME(A) body`  | Funktionsähnliches Makro mit Textersetzung           |
| `#undef NAME`          | Einen zuvor definierten Namen aufheben                |
| `#ifdef NAME`          | Block einschließen, wenn NAME definiert ist          |
| `#ifndef NAME`         | Block einschließen, wenn NAME NICHT definiert ist    |
| `#if EXPR`             | Block einschließen, wenn Ausdruck ungleich Null      |
| `#else`                | Alternativer Block                                    |
| `#endif`               | Bedingten Block beenden                               |

**`#if`-Ausdrücke** unterstützen:
- Ganzzahl-Literale: `#if 1`, `#if 0`
- Definierte Namen (1 wenn definiert, 0 wenn nicht): `#if ESP32`
- `defined(NAME)`-Operator: `#if defined(ESP32)`
- Logische Operatoren: `&&`, `||`, `!`
- Vergleich: `==`, `!=`, `>`, `<`, `>=`, `<=`
- Klammern zur Gruppierung

```c
#if defined(ESP32) && !defined(USE_LEGACY)
  // ESP32-spezifischer moderner Code
#endif
```

**Hinweise:**
- Bedingungen können verschachtelt werden
- Übersprungener Code wird nicht kompiliert (muss keine gültige Syntax sein)
- Zeilennummern in Fehlermeldungen bleiben erhalten

---

## Kommentare

```c
// Einzeiliger Kommentar

/* Mehrzeiliger
   Kommentar */
```

---

## Typumwandlung

### Explizite Umwandlungen
```c
float f = 3.14;
int i = (int)f;         // schneidet auf 3 ab

int x = 42;
float y = (float)x;     // konvertiert zu 42.0

int ch = 321;
char c = (char)ch;      // maskiert auf 0xFF -> 65 ('A')

int b = (bool)42;       // ungleich Null -> 1
```

### Implizite Konvertierungen
Wenn `int` und `float` in einem Ausdruck gemischt werden, wird der `int`-Operand automatisch zu `float` heraufgestuft:
```c
int a = 5;
float b = 2.5;
float c = a + b;    // a wird zu float heraufgestuft, Ergebnis = 7.5
```

---

## sizeof-Operator

`sizeof` ist ein **Übersetzungszeit**-Operator, der zu einer Ganzzahl-Konstante aufgelöst wird. Keine Laufzeitkosten — der Compiler faltet den Wert direkt in den Bytecode.

### Formen

```c
sizeof(typ)       // int, float, char, bool, struct Tag oder Typedef-Name
sizeof(name)      // deklarierte Variable, Array oder Struct
sizeof name       // wie oben, ohne Klammern
```

### Größen (Bytes, nach C-Konvention)

| Objekt             | sizeof |
|--------------------|--------|
| `int`, `float`     | 4      |
| `char`, `bool`     | 1      |
| `char buf[40]`     | 40     |
| `int arr[10]`      | 40     |
| `float ff[5]`      | 20     |
| `struct Foo`       | Summe der Member-Bytes |
| `struct Foo v[N]`  | N x sizeof(struct Foo) |

**Hinweis:** In TinyCs VM belegt jeder Skalar intern einen 32-Bit-Slot, aber `sizeof` liefert immer Bytes wie in Standard-C. `sizeof(char)` ist **1**, nicht 4.

### Beispiele

```c
char buf[80];
int  arr[10];

int a = sizeof(int);               // 4
int b = sizeof(buf);               // 80
int n = sizeof(arr) / sizeof(int); // 10 (Elementzahl-Idiom)

struct Frame { int id; char name[8]; float v; };
int s = sizeof(struct Frame);      // 16 (4 + 8 + 4)
```

### In konstanten Ausdrücken

`sizeof` kann in Array-Größen verwendet werden, da es zu einer Konstante faltet:

```c
char header[8];
char packet[sizeof(header) + 32];   // packet[40]
```

### Nicht unterstützt

```c
sizeof(arr[0])     // FEHLER — beliebige Ausdruecke nicht erlaubt
sizeof(x + y)      // FEHLER
```

Alternative: für die Elementgröße eines Arrays `sizeof(typ)` direkt nutzen, z.B. `sizeof(arr) / sizeof(int)`.

---

## Ternärer Operator

Der Bedingungsausdruck `Bedingung ? Wert_wenn_wahr : Wert_wenn_falsch`:

```c
int abs_val = (x >= 0) ? x : -x;
float clamped = (t > 100.0) ? 100.0 : t;

// Verschachtelter Ternaer
int grade = (score >= 90) ? 3 : (score >= 70) ? 2 : 1;
```

Der Ergebnistyp folgt den üblichen int/float-Umwandlungsregeln.

**Zeichenketten-Ternär** — ein Ternär, dessen beide Zweige Zeichenketten sind
(Literale und/oder `char[]`-Variablen), darf direkt als Zeichenketten-Argument
an jede Zeichenketten-Funktion übergeben werden (`sprintf`/`printf` `%s`,
`addLog`, Quelle von `strcpy`/`strcat`, `webSend`, `responseCmnd`, …):

```c
addLog("Relay %s", on ? "ON" : "OFF");
sprintf(buf, "mode=%s", auto ? "AUTO" : manual_name);   // Literal- oder char[]-Zweig
strcpy(dst, ok ? "yes" : "no");
webSend(charging ? "<b>charging</b>" : "idle");
```

Die Bedingung wird ausgewertet und nur die Zeichenkette des gewählten Zweigs
verwendet (eine Zeigerauswahl — es wird nicht kopiert). Früher führte das zu
*„String functions require array variable, not expression"* und verlangte eine
ausdrückliche Zwischenvariable (`char w[4]; if (on) strcpy(w,"ON"); …`); dieser
Umweg ist nicht mehr nötig.

---

## enum

Benannte Ganzzahl-Konstanten, die zur Übersetzungszeit eingesetzt werden:

```c
// Globales enum
enum Color { RED = 0, GREEN = 1, BLUE = 2 };

// Negative Werte werden unterstuetzt
enum Status { OK = 0, WARN = 1, ERR = -1 };

// Automatisches Hochzaehlen (beginnt bei 0 bzw. nach dem letzten festen Wert)
enum Day { MON, TUE, WED, THU, FRI, SAT, SUN };
// MON=0, TUE=1, WED=2 ...

// Enum innerhalb einer Funktion
void process() {
    enum Mode { IDLE = 0, RUN = 1, STOP = 2 };
    int mode = RUN;
}
```

- Enum-Werte gelten als `int`-Konstanten — identisch zu `#define`
- Der Enum-Name ist optional: `enum { A, B, C }` ist gültig
- Keine Enum-Typprüfung — die Werte sind gewöhnliche Ganzzahlen

---

## Schlüsselwort const

Der Qualifizierer `const` wird bei Variablendeklarationen akzeptiert:

```c
const int MAX_RETRIES = 5;
const float PI = 3.14159;
const int TABLE_SIZE = 64;
```

- `const` hat in TinyC **keine** Wirkung zur Laufzeit — es ist nur ein
  Hinweis zur Dokumentation
- Die Variable kann technisch beschrieben werden (keine Durchsetzung)
- Erlaubt bei globalen wie lokalen Variablen
- Erlaubt in Kombination mit `static`: `static const int N = 10;`

---

## Statische lokale Variablen

Eine mit `static` deklarierte lokale Variable liegt im globalen Datenbereich, ist
aber nur innerhalb ihrer Funktion über den Namen erreichbar. Ihr Wert
**überdauert Funktionsaufrufe** — sie wird beim Programmstart mit Null
initialisiert und behält ihren Wert zwischen den Aufrufen.

```c
// Aufrufzaehler — der Wert ueberlebt die Aufrufe
int nextId() {
    static int id = 0;
    id++;
    return id;
}

void main() {
    int a = nextId();  // a = 1
    int b = nextId();  // b = 2
    int c = nextId();  // c = 3
}
```

- Der Initialisierungswert (z. B. `static int n = 5`) wird **nicht** erzeugt —
  die Variable ist beim Programmstart immer mit Null belegt. Einen von Null
  verschiedenen Startwert bei Bedarf im ersten Aufruf ausdrücklich setzen.
- `static` bei globalen Variablen verhält sich wie ein gewöhnliches Global
  (in TinyC kein Unterschied)

---

## do-while-Schleife

Siehe [Kontrollfluss → do-while-Schleife](#do-while-schleife) weiter oben.

---

## Structs

Ein `struct` fasst mehrere Felder zu einer benannten Variablen zusammen. Jedes
Feld ist ein eigener VM-Slot — keine Fuellbytes, keine Ausrichtungsvorgaben.

### Deklaration

```c
struct Point {
    float x;
    float y;
};

struct Sensor {
    float temperature;
    float humidity;
    int   status;
};
```

### Variablendeklaration und Feldzugriff

```c
struct Point p;          // lokale Struct-Variable
p.x = 3.14;
p.y = 2.71;
float dist = p.x + p.y;

// Positionsbezogene Initialisierungsliste
struct Point origin = {0.0, 0.0};
struct Point corner = {100.0, 200.0};
```

### Globale Structs

```c
struct Sensor g_sensor;     // global — bleibt zwischen Callbacks erhalten

void EverySecond() {
    g_sensor.temperature = sensorGet("DS18B20#Temperature");
    g_sensor.status = (g_sensor.temperature > 30.0) ? 1 : 0;
}
```

### Verbundzuweisung auf Feldern

Alle Verbundoperatoren funktionieren auf Struct-Feldern:

```c
struct Counter c;
c.val = 10;
c.val += 5;    // c.val = 15
c.val *= 2;    // c.val = 30
c.flags |= 0x01;
```

### Array-Felder in Structs

Ein Struct-Feld kann selbst ein Array sein — die Elementzahl steht in Klammern:

```c
struct Msg {
    int  id;
    char text[32];   // char-Array-Feld mit 32 Elementen
};

struct Stats {
    int  count;
    int  vals[8];    // int-Array-Feld
    float avg;
};
```

**Elementzugriff** über dieselbe Syntax `obj.feld[index]`:

```c
struct Msg m;
m.id = 1;
m.text[0] = 'H';
m.text[1] = 'i';
m.text[2] = 0;

// Ein Index aus einer Variablen geht ebenso
int i;
for (i = 0; i < 8; i++) {
    m.text[i] = 65 + i;  // 'A'…'H'
}
```

**Verbundzuweisungen** funktionieren auf Elementen von Array-Feldern:

```c
struct Stats s;
s.vals[0] = 10;
s.vals[0] += 5;   // 15
s.vals[0] *= 2;   // 30
```

**Ein char-Array-Feld an Zeichenketten-Funktionen übergeben** — `obj.feld`
(ohne Index) als Array-Referenz verwenden:

```c
struct Frame {
    int  seq;
    char payload[64];
};

struct Frame f;
strcpy(f.payload, "hello");
sprintf(f.payload, "seq=%d", f.seq);
addLog(f.payload);
```

**Layout**: Array-Felder belegen aufeinanderfolgende VM-Slots direkt hinter den
vorangehenden Skalarfeldern. Die Gesamt-Slot-Anzahl eines Structs ist die Summe
aller Feldgrößen (Skalarfelder je 1 Slot, Array-Felder arraySize Slots; ein
`byte`-Array-Feld belegt gepackt (N+3)/4 Slots).

### Structs als Funktionsparameter

Siehe [Structs *(seit 1.4.0)*](#structs-seit-140) weiter oben — dort ist die
Übergabe als Wert samt Rückgabe beschrieben.

### Hinweise

- Der Feldzugriff `p.x` übersetzt sich in einen Array-Slot-Offset — keine
  neuen VM-Opcodes
- Skalarfelder dürfen `int`, `float`, `char`, `bool` sein
- Array-Felder werden im Struct-Rumpf als `typ name[N]` deklariert
- Verschachtelte Structs **werden unterstützt** — `struct Outer { Point tl; }`,
  Zugriff über `o.tl.x`. Selbstbezügliche Structs (`struct Node { Node next; }`)
  hingegen nicht, da sie Zeiger voraussetzen.
- Funktionszeiger-Felder ab 1.4.2 (per typedef definierte Typen) —
  `cmds[i].handler(args)` läuft über `OP_CALL_INDIRECT`.
- Keine 2D-Array-Felder. Keine Unions. Keine Bitfelder. Keine Zeigertypen.

---

## typedef

`typedef` erzeugt einen Typ-Alias. Nutzbar mit einfachen Typen und mit Structs.

### Alias für einfache Typen

```c
typedef int   pin_t;
typedef float celsius_t;
typedef int   millisec_t;

pin_t led = 5;
celsius_t temp = 23.5;
millisec_t timeout = 1000;
```

### Alias für ein benanntes Struct

Erlaubt die Verwendung des Typnamens ohne das Schlüsselwort `struct`:

```c
struct Vec2 { float x; float y; };
typedef struct Vec2 Vec2;

Vec2 v;          // kein 'struct' davor noetig
v.x = 1.0;
```

### typedef für ein anonymes Struct

Struct definieren und in einer Deklaration benennen:

```c
typedef struct {
    int r;
    int g;
    int b;
} Color;

Color red = {255, 0, 0};
Color sky;
sky.b = 235;
```

### Verkettete Aliase

```c
typedef int myint;
typedef myint counter_t;   // Alias eines Alias
counter_t n = 0;
```

### typedef innerhalb von Funktionen

`typedef` darf im Rumpf einer Funktion stehen. Der Alias gilt für den Rest
der Funktion.

```c
void process() {
    typedef float weight_t;
    weight_t kg = 72.5;
}
```

---

## Eingebaute Funktionen

### Ausgabe

| Funktion                | Beschreibung                       |
|-------------------------|-------------------------------------|
| `print(int value)`      | Ganzzahl + Zeilenumbruch ausgeben   |
| `print("literal")`     | String-Literal ausgeben (automatisch erkannt) |
| `print(char buf[])`    | Char-Array als String ausgeben (automatisch erkannt) |
| `printStr("literal")`   | Zeichenketten-Literal ausgeben (explizit) |
| `printString(char arr[])` | Null-terminiertes Char-Array ausgeben (explizit) |

> **Hinweis:** `print()` erkennt den Argumenttyp automatisch. Bei einem String-Literal wird der String ausgegeben. Bei einem `char[]`-Array wird der Inhalt als String ausgegeben. Bei einem `int` wird der numerische Wert ausgegeben. Die expliziten Funktionen `printStr`/`printString` sind weiterhin verfügbar, aber selten nötig.

### GPIO

| Funktion                             | Beschreibung                          |
|--------------------------------------|---------------------------------------|
| `pinMode(int pin, int mode)`         | Pin-Modus setzen (1=INPUT, 3=OUTPUT, 5=INPUT_PULLUP, 9=INPUT_PULLDOWN) |
| `pinMode(int pin, 256 + flags)`      | **Nur Pad-Flags (ESP32)**: der Pin behält seine Funktion (UART-TX, PWM, GPIO), nur die elektrischen Flags ändern sich. `flags`: 1 = Open-Drain, 2 = Pull-up, 4 = Pull-down, addiert; der Wert ist der vollständige Satz, `256` schaltet also alle drei ab. Für einen Halbduplex-Bus: `h = serialBegin(rx, tx, baud, 3, 64); pinMode(tx, 257);` macht den UART-TX Open-Drain (RX und TX an einer Leitung mit einem externen Pull-up; RX liest dann auch die eigenen Bytes). `serialClose` stellt das TX-Pad wieder her. Auf einem UART-Pin **nicht** `pinMode(pin, 0x13)` (Arduino OUTPUT_OPEN_DRAIN) benutzen: das holt den Pin als GPIO zurück und löst den UART. |
| `digitalWrite(int pin, int value)`   | HIGH(1) oder LOW(0) schreiben         |
| `int digitalRead(int pin)`           | Pin-Zustand lesen                     |
| `int analogRead(int pin)`            | Analogwert lesen (0–4095)             |
| `analogWrite(int pin, int value)`    | PWM-Wert schreiben                    |
| `gpioInit(int pin, int mode)`        | Pin von Tasmota freigeben + pinMode   |
| `int pinFree(int pin)`               | Weiche Prüfung: liefert 1, wenn der Pin frei nutzbar ist (nicht von der laufenden Tasmota-Konfiguration belegt/gesperrt), sonst 0. Hält das Programm **nicht** an — so kann ein Skript `pinMode`/`owSetPin` usw. an einem konfigurierbaren Pin absichern, statt bei veralteter Konfiguration abzustürzen. |

### Schneller GPIO-Multiplexer (`fastMux`)

Eine IRAM-Hardware-Timer-ISR, die einen Scan-Puffer aus Pin-Mustern direkt in die
GPIO-Set/Clear-Register (Pins 0–31) schreibt — jitterfreies LED-Matrix- / 7-Segment-
/ Charlieplex-Multiplexing, weit ruhiger als das Schalten der Pins aus der VM-Schleife.
Portiert vom Scripter `ESP32_FAST_MUX`. **Per `USE_TINYC_FAST_MUX` aktiviert, standardmäßig
aus, nur Dual-Core-Xtensa** (klassischer ESP32 oder ESP32-S3; RISC-V C-Serie und ESP8266
ausgeschlossen → der Aufruf liefert `-1`).

| Aufruf | Beschreibung |
|--------|--------------|
| `int fastMux(0, period_us, buf, len)` | **Start**: die `len` in `buf[]` aufgelisteten GPIOs als Ausgänge konfigurieren und die Scan-ISR alle `period_us` Mikrosekunden laufen lassen (1-MHz-Timer-Basis). Liefert 0 bei Erfolg, -1 wenn nicht unterstützt / nicht gebaut. |
| `int fastMux(1, 0, buf, 0)`           | Timer + ISR **stoppen**. |
| `int fastMux(2, 0, buf, len)`         | Scan-Sequenz **laden** (`buf[]`, `len` Schritte), die die ISR durchläuft, um die konfigurierten Pins zu setzen/löschen. |
| `int fastMux(3, 0, buf, 0)`           | Aktuelle Scan-Position **lesen**. |

Den Scan-Puffer-Aufbau zeigen `examples/fast_mux.tc` und `examples/clock_7seg.tc`
(eine 7-Segment-Uhr).

### DMX-Ausgabe

DMX-512-Universum über einen GPIO ausgeben (nutzt das RMT-Peripheral). Kanäle
sind 1-basiert, Werte `0..255`.

| Funktion | Beschreibung |
|----------|-------------|
| `int dmxInit(int gpio)` | DMX-Ausgabe an `gpio` initialisieren. Liefert 1 bei Erfolg, 0 bei Fehler. |
| `dmxWrite(int channel, int value)` | DMX-`channel` (1..512) auf `value` (0..255) setzen. Gepuffert; wird beim laufenden DMX-Refresh gesendet. |

### Zeitsteuerung

| Funktion                         | Beschreibung                        |
|----------------------------------|-------------------------------------|
| `delay(int ms)`                  | Millisekunden warten                |
| `delayMicroseconds(int us)`      | Mikrosekunden warten                |
| `int millis()`                   | Millisekunden seit Programmstart    |
| `int micros()`                   | Mikrosekunden seit Programmstart    |

### Software-Timer

4 unabhängige Countdown-Timer (IDs 0-3) basierend auf `millis()`. Timer laufen unabhängig von Callbacks — setzen Sie einen Timer in `main()` oder einem beliebigen Callback, prüfen Sie ihn in `EveryLoop()`.

| Funktion                              | Beschreibung                                              |
|---------------------------------------|-----------------------------------------------------------|
| `timerStart(int id, int ms)`          | Timer `id` (0-3) mit `ms` Millisekunden Timeout starten  |
| `int timerDone(int id)`               | Gibt 1 zurück wenn Timer abgelaufen (oder nie gestartet), 0 wenn laufend |
| `timerStop(int id)`                   | Timer abbrechen                                           |
| `int timerRemaining(int id)`          | Verbleibende Millisekunden (0 wenn abgelaufen/gestoppt)   |

**Beispiel — Wiederholender Timer mit Timeout:**
```c
int counter;

void main() {
    counter = 0;
    timerStart(0, 5000);    // Timer 0: alle 5 Sekunden
    timerStart(1, 60000);   // Timer 1: nach 1 Minute stoppen
}

void EveryLoop() {
    if (timerDone(0)) {
        counter++;
        print(counter);
        timerStart(0, 5000);  // fuer naechstes Intervall neu starten
    }
    if (timerDone(1)) {
        timerStop(0);         // wiederholenden Timer stoppen
    }
}
```

### Seriell

Es können bis zu 3 serielle Ports gleichzeitig geöffnet sein. `serialBegin()` gibt einen **Handle** (0–2) zurück, der an alle anderen seriellen Funktionen übergeben werden muss. Bei Fehler wird -1 zurückgegeben.

| Funktion                                          | Beschreibung                                              |
|---------------------------------------------------|-----------------------------------------------------------|
| `int serialBegin(int rx, int tx, int baud, int config, int bufsize)` | Seriellen Port öffnen, gibt Handle (0–2) oder -1 bei Fehler |
| `serialPrint(int h, "literal")`                   | Zeichenkette auf Port `h` ausgeben                        |
| `serialPrintInt(int h, int value)`                | Ganzzahl auf Port `h` ausgeben                            |
| `serialPrintFloat(int h, float value)`            | Gleitkommazahl auf Port `h` ausgeben                      |
| `serialPrintln(int h, "literal")`                 | Zeichenkette + Zeilenumbruch auf Port `h`                 |
| `int serialRead(int h)`                           | Byte von Port `h` lesen (-1 wenn keines verfügbar)       |
| `int serialAvailable(int h)`                      | Verfügbare Bytes auf Port `h`                            |
| `serialClose(int h)`                              | Port `h` schließen                                       |
| `serialWriteByte(int h, int b)`                   | Einzelnes Byte an Port `h` senden                         |
| `serialWrite(int h, char str[])`                  | Char-Array an Port `h` senden (binär-sicher)             |
| `serialWriteBytes(int h, char buf[], int len)`    | `len` Bytes aus Buffer an Port `h` senden                 |
| `int serialReadArray(int h, arr[], int len)`      | Bis zu `len` Bytes am Stück nach `arr` — **ein Systemaufruf für den ganzen Block**. `arr` darf `int[]` (ein Byte je Slot) oder `byte[]` (gepackt) sein. Liefert die Anzahl, 0 wenn nichts da ist; wartet nie |

> ⚠️ **`serialRead()` kostet einen Systemaufruf je Byte.** Am ESP32-S3 gemessen
> (13.09.2026, echtes Gerät): 95.969 serielle Systemaufrufe je Sekunde, eine
> leere Schleife schafft 333.333 — rund 10 µs je Byte. Bei 230.400 Baud
> (23 kB/s) ist die VM allein mit dem Abholen zu einem Viertel ausgelastet.
> Für alles, was strömt, `serialReadArray()`.
>
> ⚠️ `serialWriteBytes()` schrieb bei `len > 256` **gar nichts** — kein Fehler,
> kein Rückgabewert, nur Stille. Es schreibt jetzt häppchenweise.


**`serialBegin` Parameter:**
- `rx` — GPIO-Pin für Empfang (-1 zum Deaktivieren, z.B. nur-TX Geräte)
- `tx` — GPIO-Pin für Senden (-1 zum Deaktivieren, z.B. nur-RX Geräte)
- `baud` — Baudrate (z.B. 9600, 115200)
- `config` — Serielles Frame-Format (siehe Tabelle), Standard 3 = 8N1
- `bufsize` — Empfangspuffer-Größe in Bytes (64–2048)

**Serielle Konfigurations-Werte:**

| Wert | Format | Wert | Format | Wert | Format |
|------|--------|------|--------|------|--------|
| 0    | 5N1    | 8    | 5E1    | 16   | 5O1    |
| 1    | 6N1    | 9    | 6E1    | 17   | 6O1    |
| 2    | 7N1    | 10   | 7E1    | 18   | 7O1    |
| **3**| **8N1**| 11   | 8E1    | 19   | 8O1    |
| 4    | 5N2    | 12   | 5E2    | 20   | 5O2    |
| 5    | 6N2    | 13   | 6E2    | 21   | 6O2    |
| 6    | 7N2    | 14   | 7E2    | 22   | 7O2    |
| 7    | 8N2    | 15   | 8E2    | 23   | 8O2    |

**Beispiel — ein Port:**
```c
// LD2410 Radar: RX=Pin 16, TX=Pin 17, 256000 Baud, 8N1, 256 Byte Puffer
int ser = serialBegin(16, 17, 256000, 3, 256);
if (ser < 0) { addLog("Seriell Fehler"); }

// Nur-TX fuer MP3-Modul: kein RX, TX=Pin 4, 9600 Baud
int mp3 = serialBegin(-1, 4, 9600, 3, 64);
serialWriteByte(mp3, 0x7E);
```

**Beispiel — zwei Ports gleichzeitig:**
```c
int radar = serialBegin(16, 17, 256000, 3, 256);  // Handle 0
int gps   = serialBegin(18, 19,   9600, 3, 256);  // Handle 1

void EverySecond() {
  while (serialAvailable(gps) > 0) {
    int b = serialRead(gps);
    // GPS-Byte verarbeiten...
  }
}
```

### 1-Wire

| Funktion                          | Beschreibung                                               |
|-----------------------------------|------------------------------------------------------------|
| `owSetPin(int pin)`               | GPIO-Pin für nativen 1-Wire-Bus setzen                    |
| `int owReset()`                   | Reset-Puls senden, 1 bei Präsenz-Erkennung                |
| `owWrite(int byte)`               | Ein Byte auf den Bus schreiben                             |
| `int owRead()`                    | Ein Byte vom Bus lesen                                     |
| `owWriteBit(int bit)`             | Ein einzelnes Bit schreiben (0 oder 1)                     |
| `int owReadBit()`                 | Ein einzelnes Bit lesen                                    |
| `owSearchReset()`                 | ROM-Suchstatus zurücksetzen                               |
| `int owSearch(char rom[])`        | Nächstes Gerät finden, 8-Byte-ROM in `rom[]` speichern, 1 bei Erfolg |

> Die nativen 1-Wire-Funktionen verwenden hardware-getimtes Bit-Banging in C — keine externe Bibliothek nötig. Ein 4,7 kΩ Pull-up-Widerstand auf der Datenleitung ist erforderlich. Für lange Busse oder störanfällige Umgebungen kann eine DS2480B Seriell-zu-1-Wire-Brücke verwendet werden (siehe `examples/onewire.tc`).

### Mathematik

| Funktion                                            | Beschreibung                     |
|-----------------------------------------------------|----------------------------------|
| `int abs(int value)`                                | Absolutwert                      |
| `int min(int a, int b)`                             | Minimum zweier Werte             |
| `int max(int a, int b)`                             | Maximum zweier Werte             |
| `int map(int val, int fLo, int fHi, int tLo, int tHi)` | Wert von einem Bereich auf einen anderen abbilden |
| `int random(int min, int max)`                      | Zufällige Ganzzahl im Bereich   |
| `float sqrt(float x)`                               | Quadratwurzel                    |
| `float sin(float x)`                                | Sinus (Bogenmaß)                |
| `float cos(float x)`                                | Kosinus (Bogenmaß)              |
| `float exp(float x)`                                | Exponentialfunktion (e^x)        |
| `float log(float x)`                                | Natürlicher Logarithmus (ln x)  |
| `float pow(float basis, float exp)`                  | Potenz (basis^exp)               |
| `float acos(float x)`                               | Arkuskosinus (Bogenmaß)         |
| `float intBitsToFloat(int bits)`                     | Int als IEEE 754 Float interpretieren |
| `int floor(float x)`                                | Ganzzahlanteil (Richtung −∞)     |
| `int ceil(float x)`                                 | Ganzzahlanteil + 1 (Richtung +∞) |
| `int round(float x)`                                | Auf nächste Ganzzahl runden     |

### Zeichenketten

| Funktion                             | Beschreibung                         |
|--------------------------------------|--------------------------------------|
| `int strlen(char arr[])`             | Zeichenkettenlänge (ohne Null)      |
| `strcpy(char dst[], char src[])`     | Zeichenkette kopieren                |
| `strcpy(char dst[], "literal")`      | Literal in Array kopieren            |
| `strcat(char dst[], char src[])`     | Zeichenkette verketten               |
| `strcat(char dst[], "literal")`      | Literal verketten                    |
| `int strcmp(char a[], char b[])`     | Vergleich: gibt -1, 0 oder 1 zurück |
| `printString(char arr[])`            | Zeichenkette ausgeben                |

**Zeichenketten-Operatoren:** `char[]`-Variablen unterstützen auch `=`, `+=` und `+` für Zeichenkettenzuweisung und -verkettung — siehe Abschnitt [Zeichenketten](#zeichenketten).

### sprintf — Formatierte Zeichenketten

Einen oder mehrere Werte in einem einzigen Aufruf in ein char-Array formatieren. Der Compiler erkennt den Typ jedes Wertes automatisch und expandiert mehrere Argumente zur Compilezeit.

| Funktion | Beschreibung |
|----------|-------------|
| `int sprintf(char dst[], "fmt", val, ...)` | Wert(e) in dst formatieren (überschreibt). Typ automatisch erkannt. |
| `int sprintfAppend(char dst[], "fmt", val, ...)` | Wert(e) formatieren, an Ende von dst anfügen. Typ automatisch erkannt. |

> **Alte Varianten:** `sprintfInt`, `sprintfFloat`, `sprintfStr`, `sprintfAppendInt`, `sprintfAppendFloat`, `sprintfAppendStr` funktionieren weiterhin.

**Format-Spezifikatoren:** `%d` `%i` `%x` (int), `%f` `%.Nf` `%e` `%g` (float), `%s` (Zeichenkette).
Alle Funktionen geben die Gesamtlänge der Zeichenkette zurück.

```c
char buf[128];
char name[] = "sensor";
int id = 1;
float temp = 23.5;

// Mehrere Werte in einem Aufruf:
sprintf(buf, "id=%d temp=%.1f name=%s", id, temp, name);
// buf = "id=1 temp=23.5 name=sensor"

// sprintfAppend haengt an bestehenden Inhalt an:
sprintf(buf, "ID=%d", id);
sprintfAppend(buf, " val=%.1f", temp);
// buf = "ID=1 val=23.5"
```

### Datei-E/A

Dateien auf dem ESP32-Dateisystem (LittleFS) lesen und schreiben. In der Browser-IDE werden Dateien in einem virtuellen Dateisystem simuliert.

| Funktion                                   | Beschreibung                                          |
|--------------------------------------------|-------------------------------------------------------|
| `int fileOpen("path", mode)`               | Datei öffnen, gibt Handle (0–3) oder -1 bei Fehler zurück |
| `int fileClose(handle)`                    | Datei-Handle schließen, gibt 0 oder -1 zurück      |
| `int fileRead(handle, char buf[], max)`    | Bis zu max Bytes in buf lesen, gibt Anzahl zurück    |
| `int fileWrite(handle, char buf[], len)`   | len Bytes aus buf schreiben, gibt Anzahl zurück      |
| `int fileReadBin(handle, int arr[], count)`  | Bis zu `count` int32-Elemente als 4-Byte-Little-Endian lesen; liefert die tatsächlich gelesenen Elemente (oder -1 bei falschen Argumenten). Funktioniert für `int[]` und `float[]`, da beide im Speicher int32 sind. **Bei einem `byte[]` werden stattdessen ROHE Bytes gelesen** (ein Dateibyte je Element), `count` ist dann eine Byte-Anzahl |
| `int fileWriteBin(handle, int arr[], count)` | `count` int32-Elemente als 4-Byte-Little-Endian schreiben; liefert die tatsächlich geschriebenen Elemente (oder -1 bei falschen Argumenten). Gleiche Doppelbedeutung wie `fileReadBin` — praktisch für Diagramm-Historie und ähnliche Formate mit fester Satzlänge. Bei einem `byte[]` ebenfalls rohe Bytes |
| `int fileRename(von, nach)`                | Datei umbenennen/verschieben. `0` = ok, `-1` = Fehler. Schlägt fehl (und ändert nichts), wenn die Quelle fehlt, das **Ziel schon existiert** (wird nie stillschweigend überschrieben — ein Tippfehler im Zielnamen darf keine Daten vernichten) oder Quelle und Ziel auf verschiedenen Dateisystemen liegen (`/ffs/` vs. `/sdfs/` — `rename` kann nicht dazwischen kopieren). Beide Pfade müssen feste Zeichenketten sein (der Übersetzer lehnt `char[]`-Puffer ab); für einen errechneten Zielnamen die Datei mit `fileOpen`/`fileRead`/`fileWrite` kopieren. Praktisch für „schon erledigt"-Vermerke: eine Eingabedatei nach `<name>.done` umbenennen, dann ist ihr bloßes Vorhandensein die Markierung — ohne zusätzliche Zustandsdatei. |
| `int fileExists("path")`                   | Prüfen ob Datei existiert: 1=ja, 0=nein             |
| `int fileDelete("path")`                   | Datei löschen, gibt 0=ok, -1=Fehler zurück         |
| `int fileSize("path")`                     | Dateigröße in Bytes, -1 bei Fehler                  |
| `int fileSeek(handle, offset, whence)`     | Zur Position springen. Gibt 1=ok, 0=Fehler zurück   |
| `int fileTell(handle)`                     | Aktuelle Position in Datei, -1 bei Fehler             |
| `int fsInfo(int sel)`                      | Dateisystem-Info: sel=0 → Gesamtgröße KB, sel=1 → frei KB |
| `int fileOpenDir("path")`                  | Verzeichnis zum Auflisten öffnen, gibt Handle oder -1 zurück |
| `int fileReadDir(handle, char name[])`     | Nächsten Dateinamen in name lesen. Gibt 1=Eintrag, 0=Ende zurück |

**Dateimodi:** `0` = Lesen, `1` = Schreiben (Erstellen/Abschneiden), `2` = Anfügen

**Seek-Modus (whence):** `0` = SEEK_SET (vom Anfang), `1` = SEEK_CUR (von aktueller Position), `2` = SEEK_END (vom Ende)

**Hinweise:**
- Dateipfade können Zeichenketten-Literale oder char[]-Variablen sein (z.B. `"/data.txt"`)
- **Dateisystem-Auswahl** (Scripter-kompatibel): Standard ist SD-Karte (`ufsp`). Präfix `/ffs/` für Flash, `/sdfs/` für SD-Karte explizit: `fileOpen("/ffs/config.txt", 0)` öffnet von Flash, `fileOpen("/data.txt", 0)` öffnet von SD-Karte
- **USB-Stick**: mit dem USB-Host-Treiber (`USE_USB_HOST_MSC`, siehe `docs/USB_HOST_DE.md`) ist ein eingehängter FAT-Stick über das Präfix `/usb/` erreichbar: `fileOpen("/usb/log.csv", 2)`. Ohne eingehängten Stick liefert `fileOpen` -1. `rename` kann nicht zwischen `/ffs/`, `/sdfs/` und `/usb/` verschieben.
- **Nur Literale**: `fileSize`, `fileMkdir`, `fileRmdir` und `fileRename` nehmen feste Zeichenketten, keine `char[]`-Puffer (Übersetzerfehler). Eine Datei mit errechnetem Namen misst man, indem man sie öffnet, `fileSeek(h, 0, 2)` und `fileTell(h)` aufruft; einen Ordner mit errechnetem Namen legt `tasmCmd("UfsMkdir /usb/ordner/unter")` an (samt Elternordnern, Präfixe wie oben).
- `webSendFile("/seite.html")` nimmt einen Pfad **ohne** Präfix und sucht zuerst auf der SD-Karte, dann im Flash.
- Maximal 4 gleichzeitig geöffnete Dateien (ESP32), 8 im Browser
- Puffer-Argumente (`buf`) müssen `char`-Arrays sein, keine Zeichenketten-Literale
- `fileRead` gibt die tatsächlich gelesene Byteanzahl zurück (kann weniger als `max` sein)
- Schließen Sie Dateien immer, wenn Sie fertig sind, um Handles freizugeben

```c
// Beispiel: Schreiben und zuruecklesen
char data[32];
char buf[32];
strcpy(data, "Hello!\n");

int f = fileOpen("/test.txt", 1);   // Schreibmodus
fileWrite(f, data, strlen(data));
fileClose(f);

f = fileOpen("/test.txt", 0);       // Lesemodus
int n = fileRead(f, buf, 31);
buf[n] = 0;
fileClose(f);
printString(buf);                    // gibt "Hello!" aus

fileDelete("/test.txt");             // aufraeumen

// Beispiel: Dateien in einem Verzeichnis auflisten
char fname[64];
int dir = fileOpenDir("/images");
if (dir >= 0) {
    while (fileReadDir(dir, fname)) {
        printString(fname);
        print("\n");
    }
    fileClose(dir);
}
```

**Hinweise zur Verzeichnisauflistung:**
- `fileOpenDir` belegt einen Datei-Handle-Slot (gleicher Pool wie `fileOpen`), mit `fileClose` schließen
- `fileReadDir` gibt nur Dateinamen zurück (kein Pfad-Präfix), überspringt Unterverzeichnisse
- Pfad-Argument kann ein String-Literal oder eine char-Array-Variable sein

### Erweiterte Dateioperationen

Dateisystemverwaltung, strukturierte Array-Ein-/Ausgabe und Logdatei-Rotation.

| Funktion | Beschreibung |
|----------|--------------|
| `int fileFormat()` | LittleFS-Dateisystem formatieren (löscht alle Daten). Gibt 0=ok zurück |
| `int fileMkdir("pfad")` | Verzeichnis erstellen. Gibt 1=ok, 0=Fehler zurück |
| `int fileRmdir("pfad")` | Verzeichnis entfernen. Gibt 1=ok, 0=Fehler zurück |
| `int fileReadArray(float arr[], handle [, count])` | Tab/Komma-getrennte **Float**-Werte in Array lesen (gestreamt, beliebige Größe). `count` begrenzt die Anzahl (Standard: Array-Kapazität, stoppt bei EOF). Gibt gelesene Elemente zurück |
| `fileWriteArray(float arr[], handle, count)` | `count` **Float**-Werte als Tab-getrennten Text (Standard 2 Nachkommastellen) + Zeilenumbruch schreiben. `count` explizit (wie `fileWriteBin`), damit kleine globale Arrays die richtige Länge schreiben |
| `fileWriteArray(float arr[], handle, count, append)` | append=1 hält die Zeile offen (Tab am Ende), um mehrere Arrays in einer Zeile abzulegen |
| `fileWriteArray(float arr[], handle, count, append, decimals)` | `decimals` = max. Nachkommastellen pro Wert, nachgestellte Nullen entfernt (0–7). Kleiner = kleinere Datei |
| `int fileLog("datei", char str[], limit)` | String + Zeilenumbruch an Datei anhängen. Erste Zeile entfernen wenn Datei `limit` Bytes überschreitet. Gibt Dateigröße zurück |
| `int fileDownload("datei", char url[])` | URL-Inhalt in Datei herunterladen. Gibt HTTP-Statuscode zurück (200=ok), -4 wenn 5 min lang kein Byte kam (Datei dann unvollständig). Kompatibel mit Scripters `frw()` |
| `int fileGetStr(char dst[], handle, "delim", index, endChar)` | Datei von Anfang nach N-tem Vorkommen des Trennzeichens durchsuchen, String bis endChar extrahieren. Gibt Stringlänge zurück. Kompatibel mit Scripters `fcs()` |

**fileReadArray / fileWriteArray Format:** Werte werden als menschenlesbarer **Float**-Text durch TAB-Zeichen getrennt gespeichert, ein Array pro Zeile — kompatibel mit Scripters `fra()`/`fwa()`. Die Datei ist eine editierbare `.csv`/`.tab`. `count` wird explizit angegeben (wie `fileWriteBin`/`fileReadBin`), da globale TinyC-Arrays (≤64 Elemente) ihre deklarierte Größe nicht mitführen — die echte Elementanzahl übergeben, damit kleine Arrays die richtige Länge lesen/schreiben. Das optionale Argument `decimals` (Standard 2) begrenzt die Nachkommastellen pro Wert (nachgestellte Nullen werden entfernt, wie Scripters Zahlenpräzision) und hält die Datei kompakt — wichtig bei großen Arrays, da kleine/gebrochene Werte sonst lange Zeichenketten erzeugen können (z. B. `0.0001234567`). Das Lesen erfolgt wertweise (gestreamt), daher funktionieren auch große Arrays (z. B. ein 1441-Slot-Chart-Puffer) ohne Zeilenlängen-Limit. Es gibt keine Integer-Variante (für kompakte Binärspeicherung `fileWriteBin`/`fileReadBin` verwenden).

```c
// Beispiel: Float-Array-Daten speichern und laden (menschenlesbar)
float values[5];
values[0] = 1.5; values[1] = 22.7; values[2] = 300.0;
values[3] = 4.25; values[4] = 500.5;

int f = fileOpen("/data.tab", 1);     // Schreibmodus
fileWriteArray(values, f, 5);         // schreibt "1.5\t22.7\t300\t4.25\t500.5\n"
fileClose(f);

float loaded[5];
f = fileOpen("/data.tab", 0);        // Lesemodus
int n = fileReadArray(loaded, f, 5); // n = 5
fileClose(f);
```

```c
// Beispiel: Rotierende Logdatei (max 4096 Bytes)
char msg[64];
strcpy(msg, "Sensorwert: 23.5C");
fileLog("/log.txt", msg, 4096);
// Haengt Zeile an, entfernt aelteste Zeile wenn Datei > 4096 Bytes
```

```c
// Beispiel: Datei aus dem Web herunterladen
char url[128];
strcpy(url, "http://192.168.1.100/data.csv");
int status = fileDownload("/data.csv", url);
// status = 200 bei Erfolg, negativ bei Fehler
```

```c
// Beispiel: 2. komma-getrenntes Feld aus CSV-Datei extrahieren
// Dateiinhalt: "name,temperature,humidity\nSensor1,23.5,65\n"
int f = fileOpen("/data.csv", 0);       // zum Lesen oeffnen
char value[32];
int len = fileGetStr(value, f, ",", 2, '\n');
// value = "23.5", len = 4 (Inhalt zwischen 2. Komma und Zeilenumbruch)
fileClose(f);
```

### Datei-Datenextraktion (IoT-Zeitreihen)

Einen Zeitbereich aus Tab-getrennten CSV-Datendateien in Float-Arrays extrahieren für die Analyse. Entwickelt für IoT-Datensammler die Sensorwerte in regelmäßigen Intervallen protokollieren.

**Dateiformat:** Erste Spalte ist ein Zeitstempel (ISO oder deutsches Format), gefolgt von Tab-getrennten Float-Werten. Erste Zeile kann eine Kopfzeile sein (wird automatisch übersprungen).

| Funktion | Beschreibung |
|----------|--------------|
| `int fileExtract(handle, char from[], char to[], col_offs, accum, int arr1[], ...)` | Zeilen extrahieren wo `from <= Zeitstempel <= to`. Sucht immer vom Dateianfang. Gibt Zeilenanzahl zurück |
| `int fileExtractFast(handle, char from[], char to[], col_offs, accum, int arr1[], ...)` | Wie oben, merkt sich Dateiposition für effiziente sequenzielle Zeitbereichsabfragen |
| `int fileRange(handle, char min[], char max[])` | Datei durchgehen (Kopfzeile wird automatisch übersprungen) und den **ersten** und **letzten** Zeitstempel in die char-Arrays `min` / `max` schreiben. Liefert die Gesamtzahl der Zeilen. Damit lässt sich die Spanne eines Protokolls ermitteln, bevor man ein `from`/`to`-Fenster für `fileExtract` wählt. |

**Parameter:**
- `handle` — offener Datei-Handle (von `fileOpen`)
- `from`, `to` — Zeitbereich als char[] (ISO `2024-01-15T12:00:00` oder Deutsch `15.1.24 12:00`)
- `col_offs` — so viele Datenspalten überspringen bevor Arrays gefüllt werden (0 = ab erster Datenspalte)
- `accum` — 0: Werte speichern, 1: zu bestehenden Array-Werten addieren (zum Kombinieren mehrerer Extraktionen)
- `arr1, arr2, ...` — variable Anzahl Int-Arrays, eines pro zu extrahierender Spalte (max. 16). Werte werden als IEEE 754 Float-Bitmuster gespeichert — Float-Variablen oder Casts zum Lesen verwenden

```c
// Beispiel: Temperatur und Luftfeuchtigkeit fuer einen Tag extrahieren
int temp[96], hum[96];  // 96 = 24h * 4 (15-Min-Intervalle)
char from[24], to[24];
strcpy(from, "15.12.21 00:00");
strcpy(to, "16.12.21 00:00");

int f = fileOpen("/daily.csv", 0);
// col_offs=4 ueberspringt WB,WR1,WR2,WR3 → startet bei ATMP_a (5. Datenspalte)
int rows = fileExtract(f, from, to, 4, 0, temp, hum);
fileClose(f);
// rows = Anzahl 15-Min-Abtastungen, temp[] und hum[] mit Floats gefuellt
```

```c
// Beispiel: Sequenzielle Tagesabfragen mit fileExtractFast
int energy[96];
char from[24], to[24];
int f = fileOpen("/yearly.csv", 0);

strcpy(from, "1.1.24 00:00");
strcpy(to, "2.1.24 00:00");
int r1 = fileExtractFast(f, from, to, 0, 0, energy);
// Naechster Tag — fileExtractFast ueberspringt bereits gescannte Daten
strcpy(from, "2.1.24 00:00");
strcpy(to, "3.1.24 00:00");
int r2 = fileExtractFast(f, from, to, 0, 0, energy);
fileClose(f);
```

### Zeit- / Zeitstempel-Funktionen

Zeitstempel-Konvertierung und -Arithmetik. Unterstützt ISO-Webformat (`2024-01-15T12:30:45`) und deutsches Gebietsformat (`15.1.24 12:30`). Kompatibel mit Scripters `tstamp`, `cts`, `tso`, `tsn`, `s2t`.

| Funktion | Beschreibung |
|----------|--------------|
| `int timeStamp(char buf[])` | Aktuellen Tasmota-Zeitstempel in buf schreiben. Gibt 0 zurück |
| `int timeConvert(char buf[], flg)` | Zeitstempel-Format in-place konvertieren. 0=Deutsch→Web, 1=Web→Deutsch. Gibt 0 zurück |
| `int timeOffset(char buf[], days)` | `days` Tage zum Zeitstempel in buf addieren (in-place). Gibt 0 zurück |
| `int timeOffset(char buf[], days, zeroFlag)` | Mit `zeroFlag`=1: zusätzlich Uhrzeit auf Null setzen (HH:MM:SS→00:00:00) |
| `int timeToSecs(char buf[])` | Zeitstempel-String in Epochensekunden umwandeln. Gibt Sekunden zurück |
| `int utcSecs()` | Aktuelle **UTC**-Unix-Epoche (echtes UTC, anders als `timeToSecs(timeStamp())` = lokal-als-UTC). Für Request-Signierung / API-Stamps |
| `int secsToTime(char buf[], secs)` | Epochensekunden in ISO-Zeitstempel-String in buf umwandeln, **in UTC** (Gerät und IDE-Simulator; `timeToSecs` liest einen Zeitstempel ebenfalls als UTC). Gibt 0 zurück |

**Format-Erkennung:** `timeConvert` und `timeOffset` erkennen das Eingabeformat automatisch (ISO wenn `T` enthalten, sonst Deutsch) und konvertieren entsprechend.

```c
// Beispiel: Aktuelle Zeit holen und Formate konvertieren
char ts[24];
timeStamp(ts);               // ts = "2024-06-15T14:30:00"

char de[24];
strcpy(de, ts);
timeConvert(de, 1);          // de = "15.6.24 14:30"

timeConvert(de, 0);          // de = "2024-06-15T14:30:00" (zurueck zu Web)
```

```c
// Beispiel: Datumsarithmetik
char ts[24];
timeStamp(ts);               // "2024-06-15T14:30:00"
timeOffset(ts, 7);           // "2024-06-22T14:30:00" (+ 7 Tage)
timeOffset(ts, -3, 1);       // "2024-06-19T00:00:00" (- 3 Tage, Zeit nullen)
```

```c
// Beispiel: In Sekunden umwandeln und zurueck
char ts[24];
timeStamp(ts);
int secs = timeToSecs(ts);   // Epochensekunden

secs = secs + 3600;          // 1 Stunde addieren
secsToTime(ts, secs);        // zurueck zu Zeitstempel-String
```

### Tasmota-Befehl

Einen beliebigen Tasmota-Konsolenbefehl ausführen und die JSON-Antwort erfassen.

| Funktion                                     | Beschreibung                                          |
|----------------------------------------------|-------------------------------------------------------|
| `int tasmCmd("command", char response[])`    | Befehl ausführen, Antwort speichern, Länge zurückgeben |
| `int tasmCmd(char cmd[], char response[])`   | Befehl ausführen (char-Array), Antwort speichern |
| `tasmDefer(char cmd[])` | Einen Tasmota-Befehl zur **verzögerten** Ausführung einreihen (läuft im 50-ms-Takt, während die VM angehalten ist, der VM-Mutex also frei ist). Für Befehle, die nicht innerhalb eines Callbacks laufen dürfen — z. B. blockierende wie `SendMail` oder alles, was die VM erneut betreten könnte. Ohne Rückmeldung (fire and forget). ⚠️ Es gibt nur EINEN Warteplatz für ALLE Slots: solange ein Befehl wartet (bis zum nächsten 50-ms-Takt), wird jedes weitere `tasmDefer` verworfen (INFO-Logzeile `deferred command dropped`). Nicht mehrmals kurz hintereinander aufrufen; vormerken und selbst höchstens einen Befehl je Sekunde absetzen. |

**Hinweise:**
- Befehl kann ein String-Literal oder ein char[]-Array sein
- Der Antwortpuffer sollte ein `char`-Array sein (empfohlene Größe: 256)
- Gibt die Länge der Antwortzeichenkette zurück, oder -1 bei Fehler
- In der Browser-IDE wird eine simulierte Scheinantwort zurückgegeben
- Auf dem ESP32 werden echte Tasmota-Befehle ausgeführt und die JSON-Antwort erfasst

```c
char resp[256];
int len = tasmCmd("Status 0", resp);
if (len > 0) {
    printString(resp);   // gibt JSON-Antwort aus
}
```

### Sensor-JSON-Parsing

Einen beliebigen Tasmota-Sensorwert über seinen JSON-Pfad auslesen. Pfadsegmente werden durch `#` getrennt (gleiche Konvention wie Tasmota Scripter).

| Funktion | Beschreibung |
|----------|-------------|
| `float sensorGet("Sensor#Key")` | Sensorwert lesen, gibt float zurück |
| `float sensorGetNaN("Sensor#Key")` | Gleiche Abfrage, liefert aber NaN statt 0, wenn der Wert fehlt (ABI 33) |
| `int isNan(float x)` | 1, wenn `x` NaN ist, sonst 0 (ABI 33) |

Die Funktion löst intern eine Sensor-Statusabfrage aus und navigiert durch den JSON-Baum. Unterstützt bis zu 3 Verschachtelungsebenen.

```c
// BME280-Sensor lesen
float temp = sensorGet("BME280#Temperature");
float hum = sensorGet("BME280#Humidity");
float press = sensorGet("BME280#Pressure");

// SHT3X an Adresse 0x44 lesen
float t = sensorGet("SHT3X_0x44#Temperature");

// Energiezaehler lesen (wenn USE_ENERGY_SENSOR definiert)
float power = sensorGet("ENERGY#Power");
float voltage = sensorGet("ENERGY#Voltage");
float today = sensorGet("ENERGY#Today");

// Verschachtelt: Zigbee-Geraet
float zt = sensorGet("ZbReceived#0x2342#Temperature");

// Wert, der nicht fuer 0 gehalten werden darf (z. B. Batteriezaehler): den letzten guten behalten
float kwh = sensorGetNaN("ENERGY#Total");
if (isNan(kwh)) { return; }       // fehlt -> naechsten Takt wieder versuchen
```

**Hinweise:**
- Der Pfad muss ein Zeichenketten-Literal sein (wird zur Kompilierzeit aufgelöst)
- Gibt 0.0 zurück, wenn der Sensor oder Schlüssel nicht gefunden wird. ⚠️ Ebenso, wenn der Slot, dem der Wert gehört, in dem Moment beschäftigt ist (sein `JsonCall` wird übersprungen, `sensorGet` wartet nie): eine echte 0 und ein fehlender Wert sind nicht zu unterscheiden. Wo das zählt (Zähler, Tagesbilanzen), `sensorGetNaN` nehmen
- Gibt einen Float zurück — weisen Sie ihn einer `float`-Variable zu
- In der Browser-IDE werden Temperature=22.5, Humidity=55.0, Pressure=1013.25 simuliert

### Lokalisierte Zeichenketten

Lokalisierte Anzeigetexte von Tasmota zur Laufzeit abrufen. Die Texte entsprechen der Spracheinstellung der Firmware (z.B. `en_GB.h`, `de_DE.h`). Für Web-UI-Beschriftungen verwenden; JSON-Schlüssel bleiben auf Englisch.

| Funktion | Beschreibung |
|----------|-------------|
| `int LGetString(int index, char dst[])` | Lokalisierten Text nach `dst` kopieren, gibt Länge zurück (0 bei ungültigem Index) |

**Index-Tabelle:**

| Index | Tasmota-Define | Englisch | Deutsch |
|-------|---------------|----------|---------|
| 0 | D_TEMPERATURE | Temperature | Temperatur |
| 1 | D_HUMIDITY | Humidity | Feuchtigkeit |
| 2 | D_PRESSURE | Pressure | Luftdruck |
| 3 | D_DEWPOINT | Dew point | Taupunkt |
| 4 | D_CO2 | Carbon dioxide | Kohlendioxid |
| 5 | D_ECO2 | eCO2 | eCO2 |
| 6 | D_TVOC | TVOC | TVOC |
| 7 | D_VOLTAGE | Voltage | Spannung |
| 8 | D_CURRENT | Current | Strom |
| 9 | D_POWERUSAGE | Power | Leistung |
| 10 | D_POWER_FACTOR | Power Factor | Leistungsfaktor |
| 11 | D_ENERGY_TODAY | Energy Today | Energie Heute |
| 12 | D_ENERGY_YESTERDAY | Energy Yesterday | Energie Gestern |
| 13 | D_ENERGY_TOTAL | Energy Total | Energie Gesamt |
| 14 | D_FREQUENCY | Frequency | Frequenz |
| 15 | D_ILLUMINANCE | Illuminance | Beleuchtungsstärke |
| 16 | D_DISTANCE | Distance | Entfernung |
| 17 | D_MOISTURE | Moisture | Feuchtigkeit |
| 18 | D_LIGHT | Light | Licht |
| 19 | D_SPEED | Speed | Geschwindigkeit |
| 20 | D_ABSOLUTE_HUMIDITY | Abs Humidity | Abs Feuchtigkeit |

**Beispiel:**
```c
char lbl[32];
char buf[80];

void web_row(int idx, float val, char unit[]) {
    LGetString(idx, lbl);
    strcpy(buf, "{s}");
    strcat(buf, lbl);
    strcat(buf, "{m}");
    webSend(buf);
    sprintf(buf, "%.1f ", val);
    strcat(buf, unit);
    strcat(buf, "{e}");
    webSend(buf);
}

void WebCall() {
    web_row(0, temperature, "&deg;C");  // "Temperatur" (bei de_DE)
    web_row(1, humidity, "%");           // "Feuchtigkeit"
    web_row(2, pressure, "hPa");         // "Luftdruck"
}
```

### Tasmota-Ausgabe (Callbacks)

Daten direkt an Tasmota's Telemetrie- und Websysteme aus Callback-Funktionen senden.

| Funktion | Beschreibung |
|----------|-------------|
| `void responseAppend(char buf[])` | Zeichenkette an MQTT-JSON-Telemetrie anfügen (`ResponseAppend_P`) |
| `void responseAppend("literal")` | Zeichenketten-Literal an JSON anfügen (kein Puffer nötig) |
| `void webSend(char buf[])` | Zeichenkette an Webseiten-HTML senden (`WSContentSend`) |
| `void webSend("literal")` | Zeichenketten-Literal an Webseite senden (kein Puffer nötig) |
| `void webFlush()` | Web-Inhaltspuffer zum Client leeren (`WSContentFlush`) |
| `void addLog(char buf[])` | Nachricht ins Tasmota-Log schreiben (`AddLog` auf INFO-Ebene) |
| `void addLog("literal")` | Zeichenketten-Literal ins Tasmota-Log schreiben |
| `void addLogLevel(int level, char buf[])` | Mit bestimmter Stufe ins Tasmota-Log schreiben (1=ERROR, 2=INFO, 3=DEBUG, 4=DEBUG_MORE) |
| `void addLogLevel(int level, "literal")` | Zeichenketten-Literal mit bestimmter Stufe ins Tasmota-Log schreiben |
| `webSendJsonArray(float arr[], int count)` | Float-Array als JSON-Integer-Array ausgeben |

**Hinweise:**
- `addLog`, `webSend` und `responseAppend` akzeptieren sowohl ein char-Array als auch ein Zeichenketten-Literal
- Zeichenketten-Literal-Varianten sind effizienter — keine Kopie durch einen Puffer, direkt aus dem Konstantenpool gesendet
- Verwenden Sie `responseAppend()` innerhalb von `JsonCall()` — fügt an das MQTT-Telemetrie-JSON an
- Verwenden Sie `webSend()` innerhalb von `WebPage()` für einmaligen Seiteninhalt (Diagramme, Skripte, benutzerdefiniertes HTML)
- Verwenden Sie `webSend()` innerhalb von `WebCall()` für Sensor-ähnliche Zeilen, die periodisch aktualisiert werden
- Verwenden Sie das Format `{s}Beschriftung{m}Wert{e}` in `webSend()` für Sensor-ähnliche Tabellenzeilen
- Rufen Sie `webFlush()` periodisch auf, wenn Sie große HTML-Seiten erstellen, um den Chunked-Transfer-Puffer zu leeren (500 Bytes)
- Beginnen Sie JSON mit Komma: `",\"Key\":value"` um korrekt an die Telemetrie anzufügen
- In der Browser-IDE werden beide zur Ausgabekonsole geleitet; `webFlush()` ist eine Leeroperation
- Callback-Instruktionslimit: 200.000 (ESP32), 20.000 (ESP8266)
- Siehe [Callback-Funktionen](#callback-funktionen) für vollständige Beispiele

### HTTP-Anfragen

HTTP GET/POST-Anfragen an externe APIs stellen. URLs können Zeichenketten-Literale oder dynamisch in char-Arrays erstellt sein. Anfragen sind blockierend mit einem 5-Sekunden-Timeout.

> **⚠ Wiederholte/blockierende Netzwerkaufrufe aus einem `spawnTask`-Worker ausführen — nicht aus `EverySecond`/`Every50ms`/Befehls-Callbacks.**
> `httpGet`/`httpPost`/`sendMail` blockieren für die gesamte Anfrage (Verbindung + Übertragung — bis zu mehreren Sekunden bei einem langsamen oder **toten** Host). Auf dem **Main-Loop-Task** (der `EverySecond`, `Every50ms` und Befehls-Callbacks ausführt) hält die Firmware den VM-Mutex des Slots die ganze Zeit, was alle anderen Slots und die Tasmota-Weboberfläche blockiert, bis der Aufruf zurückkehrt. Er wird dort **bewusst** gehalten: gibt man den Mutex auf dem Main-Loop frei und nimmt ihn neu, kann ein konkurrierender Task den Main-Loop dauerhaft verkeilen — Web/LwIP tot, nur ein Spannungsreset hilft (die `4f947fb8d`-Regression). Für periodisches Polling die Anfrage daher in einem **Worker-Task** ausführen, wo der Mutex um die blockierende E/A herum **freigegeben** wird → kein Stall *und* kein Wedge. Der Worker schreibt Ergebnisse in Globals (oder ein `shareSet*`), die deine Callbacks lesen.
>
> ```c
> char url[96]; char resp[256]; float temp = 0;
>
> void poller() {                         // läuft in seinem EIGENEN FreeRTOS-Task
>     while (taskRunning("poller")) {
>         strcpy(url, "http://192.168.1.100/cm?cmnd=Status%208");
>         if (httpGet(url, resp) > 0) {
>             temp = jsonNum(resp, "StatusSNS#DS18B20#Temperature");
>         }
>         delay(5000);                     // alle 5 s pollen, ABSEITS des Main-Loops
>     }
> }
> int main() { spawnTask("poller", 8); return 0; }   // 8 KB Stack für reines HTTP, 10–16 für TLS
> ```
> Ein einmaliger Abruf in `main()` (das bereits in seinem eigenen Task läuft) ist in Ordnung — es ist der *wiederholte* Main-Loop-Callback-Fall, der blockiert.

| Funktion | Beschreibung |
|----------|-------------|
| `int httpGet(char url[], char response[])` | HTTP GET, gibt Antwortlänge oder negativen Fehler zurück |
| `int httpPost(char url[], char data[], char response[])` | HTTP POST, gibt Antwortlänge oder negativen Fehler zurück |
| `void httpHeader(char name[], char value[])` | Benutzerdefinierten Header für die nächste Anfrage setzen |
| `int jsonStr(char json[], "pfad", char out[])` | JSON parsen, String-Wert am `#`-Pfad nach `out` schreiben; gibt Länge zurück (`-1` wenn nicht vorhanden) |
| `float jsonNum(char json[], "pfad")` | JSON parsen, numerischen Wert am `#`-Pfad (in eine **float**-Variable zuweisen — siehe Hinweis) |
| `int webParse(char source[], "delim", int index, char result[])` | Nicht-JSON Antworttext parsen (siehe unten) |

**Rückgabewerte:** `> 0` = Länge des Antwortkörpers, `0` = leere Antwort, negativ = HTTP-Fehlercode (z.B. -404).

**Beispiel — Daikin-Klimaanlage Sensorabfrage:**
```c
char url[64];
char response[256];
char token[32];
int len;
int pos;

void main() {
    strcpy(url, "http://192.168.188.43/aircon/get_sensor_info");
    len = httpGet(url, response);
    // response = "ret=OK,htemp=19.0,hhum=-,otemp=7.0,err=0,cmpfreq=0"

    if (len > 0) {
        // Innentemperatur extrahieren (htemp)
        pos = strFind(response, token);  // "htemp=" finden
        strToken(token, response, ',', 3);  // 3. Token = "htemp=19.0"
        printString(token);
    }
}
```

**Beispiel — Tasmota-Befehl an ein anderes Gerät** (hier in `EverySecond` zur Kürze; für *periodisches* Polling das Worker-Muster oben verwenden, damit die Anfrage abseits des Main-Loops läuft):
```c
char url[128];
char response[512];
int len;

void EverySecond() {
    strcpy(url, "http://192.168.1.100/cm?cmnd=Status%200");
    len = httpGet(url, response);
    if (len > 0) {
        print(len);
        // Antwort mit strFind/strToken parsen...
    }
}
```

**Beispiel — POST mit benutzerdefiniertem Header:**
```c
char url[128];
char data[128];
char hname[32];
char hval[64];
char response[512];

void main() {
    strcpy(url, "http://192.168.1.100/api/data");
    strcpy(data, "{\"value\":42}");
    strcpy(hname, "Content-Type");
    strcpy(hval, "application/json");
    httpHeader(hname, hval);  // Header vor Anfrage setzen
    int len = httpPost(url, data, response);
}
```

**webParse() — Nicht-JSON Web-Antworten parsen**

Entspricht Scripters `gwr()`. Extrahiert Daten aus Klartext-HTTP-Antworten (Key=Value, CSV, zeilenbasierte Formate).

**Zwei Modi:**
- **index > 0** — `source` an `delim` aufteilen, das N-te Segment zurückgeben (1-basiert). Gibt Länge zurück.
- **index < 0** — Muster `delim=wert` finden, Wert extrahieren (stoppt bei `,`, `:` oder NUL). Gibt Länge zurück.
- **index == 0** — Keine Aktion, gibt 0 zurück.

**Beispiel — Daikin-Klimaanlage mit webParse:**
```c
char url[64];
char response[256];
char value[32];

void main() {
    strcpy(url, "http://192.168.188.43/aircon/get_sensor_info");
    int len = httpGet(url, response);
    // response = "ret=OK,htemp=19.0,hhum=-,otemp=7.0,err=0,cmpfreq=0"

    if (len > 0) {
        // Name=Wert Modus: Wert nach "htemp=" extrahieren
        webParse(response, "htemp", -1, value);  // value = "19.0"
        float temp = atof(value);
        print(temp);  // 19.0

        // Split Modus: 4. komma-getrenntes Feld holen
        webParse(response, ",", 4, value);  // value = "otemp=7.0"
        printString(value);
    }
}
```

**jsonNum() / jsonStr() — JSON-Web-Antworten parsen**

Für JSON (statt key=value-Text) den eingebauten Parser nutzen — das ist Tasmotas `JsonParser`, du musst also nicht selbst mit `strFind`/`strToken` parsen. Der Pfad ist `#`-getrennt für verschachtelte Objekte, dieselbe Syntax wie `sensorGet()` (z.B. `"StatusSNS#ENERGY#Power"`); für einen flachen Schlüssel einfach den Namen (`"soc"`). Das Quell-JSON wird bis ~640 Bytes geparst.

- `jsonStr(json, "pfad", out)` — schreibt den Wert als String nach `out`, gibt die Länge zurück (`-1` wenn der Schlüssel fehlt). Zahlen kommen als Text (`"35"` → `atoi`), Booleans als `"true"`/`"false"`.
- `jsonNum(json, "pfad")` — gibt den Wert als **float** zurück.

> ⚠️ `jsonNum` gibt die rohen float-**Bits** zurück, wenn du es einer `int`-Variable zuweist. In eine `float`-Variable lesen, oder `jsonStr` + `atoi`/`atof` verwenden, wenn du eine Ganzzahl willst.

**Beispiel — EV-Ladezustand von einem lokalen JSON-Endpunkt lesen:**
```c
char url[64];
char resp[384];
char tmp[24];

void main() {
    strcpy(url, "http://192.168.188.158:8129/soc");
    int n = httpGet(url, resp);
    // resp = {"ok":true,"soc":73,"charging":false,"range_km":320,"power_kw":11.0}
    if (n > 0) {
        jsonStr(resp, "soc", tmp);       int soc   = atoi(tmp);   // 73
        jsonStr(resp, "range_km", tmp);  int range = atoi(tmp);   // 320
        jsonStr(resp, "charging", tmp);  int chg   = (strFind(tmp, "true") >= 0);
        float pkw = jsonNum(resp, "power_kw");   // 11.0 — OK in einer float-Variable
        print(soc);
    }
}
```

### FTP-Client: Dateien auf dem NAS

Dateien auf einem FTP-Server schreiben, lesen, auflisten und verwalten: das FRITZ!NAS, eine Synology, jeder Rechner im LAN mit FTP-Dienst. Seit 1.6.68 (V32). Entstanden aus der Frage, ob ein ESP32 seine „Datenbank" auf dem Fritzbox-Speicher führen kann: der Medienserver der Box ist DLNA und nur lesend, zum SCHREIBEN bietet sie SMB und FTP, und einen brauchbaren SMB-Client gibt es für den ESP32 nicht — also FTP. (Tasmotas `USE_FTP` ist nur ein Server und hilft hier nicht; dies ist ein eigener kleiner Client.)

**Eine Sitzung je Gerät.** `ftpOpen()` meldet an und hält die Steuerverbindung; alle weiteren Aufrufe arbeiten darauf. Hat der Server die Verbindung inzwischen abgebaut (die Fritzbox tut das nach einigen Minuten Ruhe), meldet sich der nächste Aufruf still neu an — ein Logger, der alle fünf Minuten anhängt, merkt davon nichts.

| Funktion | Beschreibung |
|----------|-------------|
| `int ftpOpen(host, user, pw)` | Anmelden. `host` ist IP oder Name, auf Wunsch mit Port (`"192.168.178.1:2121"`). Gibt 0 oder einen negativen Fehler |
| `void ftpClose()` | Abmelden (QUIT) und die Sitzung freigeben |
| `int ftpPut(remote, local, int mode)` | Die Datei `local` (z. B. `"/log.csv"`, SD-Karte; `/ffs/…` für Flash) nach `remote`. `mode` 0 = ersetzen (STOR), 1 = **anhängen** (APPE). Gibt gesendete Bytes |
| `int ftpPutStr(remote, char data[], int mode)` | Dasselbe mit dem Inhalt eines `char[]`/`byte[]`-Puffers — für „die neuen Zeilen anhängen", ohne sie erst lokal zu schreiben |
| `int ftpGet(remote, local)` | Datei vom Server nach `local` holen. Gibt empfangene Bytes; bei Fehler bleibt keine halbe Datei zurück |
| `int ftpGetStr(remote, char buf[])` | Datei in einen Puffer holen, mit NUL abgeschlossen. Gibt die im Puffer abgelegten Bytes; ist die Datei größer, wird sie abgeschnitten und das Log sagt es |
| `int ftpList(dir, char buf[])` | Namen im Verzeichnis, einer je Zeile (`\n`), nach `buf`. Gibt die Zahl der Einträge. ⚠️ Was in der Zeile steht, bestimmt der Server: die Fritzbox liefert **volle Pfade** (`/FRITZ/mediabox/tctest/ftp.cfg`), andere nur den Namen. Ein leeres Verzeichnis ergibt 0 (die Box meldet dafür „550 No files found", was der Client abfängt); ein fehlendes Verzeichnis `-6` |
| `int ftpSize(remote)` | Größe einer Datei auf dem Server in Bytes |
| `int ftpDelete(remote)` | Datei löschen. 0 = ok |
| `int ftpMkdir(dir)` | Verzeichnis anlegen. 0 = ok |
| `int ftpRename(von, nach)` | Umbenennen oder verschieben. 0 = ok |

Alle Zeichenketten dürfen Literale oder `char[]` sein. `remote` ist der Pfad auf dem Server, beim FRITZ!NAS mit dem Datenträger vorn: der **interne Speicher** der Box ist `/FRITZ/mediabox/…` (die Wurzel `/FRITZ/` selbst ist nicht beschreibbar, 553), ein USB-Stick heißt wie sein Datenträger; `ftpList("/", buf)` zeigt die Namen, ebenso `fritz.box` unter FRITZ!NAS oder `curl --user … ftp://192.168.178.1/ --list-only`. Der Benutzer braucht unter *System → FRITZ!Box-Benutzer* den „Zugang zu NAS-Inhalten" mit Schreibrecht, und der FTP-Zugang muss unter *Heimnetz → Speicher (NAS)* eingeschaltet sein.

⚠️ **Lieber die IP als `fritz.box`:** die Box antwortet auf den Namen auch mit IPv6, und ein ESP32 mit IPv6 nimmt die gern — über IPv6 verweigert der FTP-Server der Box PASV („425 Can't open passive connection", 22.09.2026 gesehen). Der Client fällt dann auf EPSV zurück und kommt durch, aber die IP ist der kürzere Weg; bei Weblog 4 steht im Log, wohin der Name aufgelöst wurde.

**Rückgabe:** `>= 0` Bytes bzw. Einträge bzw. 0 = ok. `-1` keine Verbindung oder kein Willkommen, `-2` kein Netz, `-3` Anmeldung abgewiesen, `-4` PASV und EPSV abgewiesen, `-5` Datenverbindung scheitert, `-6` Befehl abgewiesen (Pfad falsch, keine Rechte, Datei fehlt), `-7` Übertragung nicht bestätigt, `-8` lokale Datei fehlt oder nicht schreibbar, `-9` gerufen, während ein Worker aktiv ist, `-10` keine Sitzung (`ftpOpen` fehlt). Jeder Fehler steht mit der Serverantwort im Tasmota-Log (`TCC: ftp …`).

**Blockierend, wie `httpPost`:** jede Übertragung dauert, und ein toter Server kostet die Verbindungszeit (`tcpConnectTimeout`, Vorgabe 2 s) plus bis zu 5 s je Antwort. Darum aus `main()` oder `TaskLoop()` rufen — beide laufen auf dem VM-Task, dort wird der Mutex während der Übertragung freigegeben, `EverySecond` und die Weboberfläche laufen weiter. Aus `EverySecond` (Main-Loop) liefe die Übertragung mit GEHALTENEM Mutex und fröre derweil alle Slots und die Weboberfläche ein — also nicht; ist auf dem Slot ein Worker aktiv, wird der Aufruf dort abgewiesen (`-9`). ⚠️ **Kein `spawnTask`-Worker für den Zeilenpuffer:** auf dem ESP32 hat ein Worker seine eigene VM und sieht Heap-Objekte des Hauptkontexts nicht — ein `char[]` über 16 Zeichen ist so eines. Der Worker sähe einen leeren Puffer, und nichts würde je gesendet (22.09.2026, an genau diesem Beispiel).

**Sinnvoll ist Anhängen in Blöcken**, nicht jeder Messwert einzeln: eine Zeile je Messung in einen Puffer, alle paar Minuten `ftpPutStr(..., 1)`.

**Zugangsdaten gehören nicht in den Quelltext.** `examples/ftp_log.tc` liest Host, Benutzer, Passwort und Zielpfad aus `/ftp.cfg` auf dem Gerät (vier Zeilen) und schreibt sie mit `FTPSAVE` dorthin zurück; das Beispiel unten ist auf das Wesentliche gekürzt.

**Dateien auf das NAS verschieben.** `#include "nas_backup.tc"` (`examples/common/`) liest dieselbe `/ftp.cfg` und kopiert lokale Dateien in einen Unterordner neben der dort genannten Datei: `nb_put(lokal, name, anhaengen)` sendet eine Datei, `nb_move(lokal, name)` sendet sie und löscht sie danach lokal — nur wenn sie sich inzwischen nicht geändert hat —, und `nb_logs()` verschiebt die fertigen Tasmota-`FileLog`-Dateien (`/log01` … `/log16`) unter eindeutigen Namen, damit ein langes Protokoll weder ein kleines Dateisystem füllt noch bei einem Reset verloren geht. Aufruf aus `TaskLoop()`. Vollständiges Beispiel: `examples/nas_log_upload.tc`.

```c
char zeilen[512];              // gesammelte Messzeilen
char stamp[24];
int  fehler = 0;
int  senden = 0;

void EverySecond() {           // sammeln ist billig; senden nicht
    if (tasm_uptime % 60 == 0) {
        char z[48];
        timeStamp(stamp);
        sprintf(z, "%s;%.1f;%.1f\n", stamp, tasm_temp, tasm_hum);
        strcat(zeilen, z);
    }
    if (tasm_uptime % 300 == 0) senden = 1;      // alle 5 Minuten
}

void TaskLoop() {              // VM-Task: hier darf gewartet werden
    delay(1000);
    if (!senden || strlen(zeilen) == 0) return;
    senden = 0;
    int r = ftpPutStr("/FRITZ/mediabox/klima.csv", zeilen, 1);   // die Sitzung aus main()
    if (r >= 0) { zeilen[0] = 0; fehler = 0; }
    else        { fehler = r; }        // Puffer bleibt, naechster Versuch in 5 min
}

int main() {
    zeilen[0] = 0;
    tcpConnectTimeout(3000);
    ftpOpen("192.168.178.1", "esp", "geheim");
    return 0;
}
```

**Lesen und aufräumen** — eine Konfiguration von der Box holen, den Ordner ansehen, Altes wegräumen:

```c
char cfg[512]; char namen[512];
int main() {
    if (ftpOpen("192.168.178.1", "esp", "geheim") != 0) return 1;
    int n = ftpGetStr("/FRITZ/mediabox/esp.cfg", cfg);       // Text in den Puffer
    int k = ftpList("/FRITZ/mediabox", namen);               // Namen, einer je Zeile
    if (ftpSize("/FRITZ/mediabox/klima.csv") > 200000) {
        ftpRename("/FRITZ/mediabox/klima.csv", "/FRITZ/mediabox/klima_alt.csv");
    }
    ftpGet("/FRITZ/mediabox/tabelle.bin", "/tabelle.bin");   // auf die SD-Karte
    ftpClose();
    return 0;
}
```

### ESP-NOW: Pakete zwischen ESPs ohne Router

ESP-NOW ist Espressifs verbindungslose 2,4-GHz-Strecke: ein Paket von bis zu **250 Byte** geht von einem ESP zum anderen über die MAC-Adresse, ohne Router und ohne Verbindungsaufbau. Ein Knoten, der einmal sendet und wieder schläft, ist nur etwa 50 ms wach, und genau das braucht ein **Batterie-Taster** (per `deepSleepGpio` auf Tastendruck aufwachen, senden, schlafen). Das Protokoll darüber liegt im Skript; eine Taster-Nummer als ein Byte genügt. ABI 34, ESP32-Familie, mit `USE_TINYC_ESPNOW` gebaut (Standard; `-DTINYC_NO_ESPNOW` lässt es weg). Ohne antwortet jeder Aufruf mit 0. Nicht zusammen mit WizMote (xdrv_77) oder TasMesh.

| Funktion | Beschreibung |
|---|---|
| `int espnowBegin(int kanal)` | ESP-NOW starten. `0` = Kanal eines verbundenen WLAN behalten (Empfänger). Bei einem Gerät mit `WiFi 0` (Knoten, verbindet nie) startet das Funkteil ohne Verbindung auf `kanal` (1-13). Gibt 1 oder 0 |
| `int espnowKey(key16)` | 16 Zeichen: ESP-NOWs eigene Verschlüsselung für die Teilnehmer, die NACH diesem Aufruf angelegt werden, auf beiden Seiten. Weniger Zeichen = kein Schlüssel. Nur Unicast, höchstens 6 verschlüsselte Teilnehmer |
| `int espnowPeer(mac)` | Teilnehmer anlegen oder ändern. `mac` = `"AA:BB:CC:DD:EE:FF"` (Literal, `#define` oder `char[]`). Wer an eine unbekannte MAC sendet, legt sie im Vorbeigehen an |
| `int espnowSend(mac, daten, len)` | `len` Byte senden (`char[]`, `byte[]` oder Literal) und bis zu 100 ms auf das Urteil des Funkteils warten: 1 nur, wenn der Teilnehmer bestätigt hat (Broadcast `FF:FF:FF:FF:FF:FF` gibt 1, wenn gesendet), sonst 0 |
| `int espnowAvailable()` | Wartende Pakete im Empfangsring (8 Pakete; ein voller Ring verwirft das neueste) |
| `int espnowRecv(mac_aus, daten_aus, max)` | Ältestes Paket holen: MAC des Absenders als `"AA:BB:CC:DD:EE:FF"` in `mac_aus` (18 Zeichen), die Bytes in `daten_aus`, gibt die Länge (0 = keins) |
| `int espnowRssi()` | RSSI in dBm des zuletzt gelesenen Pakets |
| `int espnowEnd()` | ESP-NOW beenden |

**Der Haken ist der Kanal.** ESP-NOW läuft auf dem Kanal des WLAN-Funkteils. Ein Empfänger, der am Router hängt, sitzt auf dem Kanal des Routers; ein Knoten, der nicht verbindet, muss ihn kennen (`espnowBegin(11)`), und der Router darf ihn nicht wechseln (im Router festlegen). **Ein Knoten braucht einmal den Konsolenbefehl `WiFi 0`** (wird gespeichert), sonst versucht Tasmota weiter, sich zu verbinden. Für einen Knoten außerdem `-DTC_AUTOEXEC_MIN_UPTIME=0`: der Autostart wartet nach dem Booten standardmäßig 3 s, das sind 3 s Akku je Tastendruck.

Ohne Schlüssel kann jeder in Reichweite ein Paket schicken. Wenn das zählt: Zähler und `hmacSha256` davon in die Nutzdaten legen, oder `espnowKey`. **Die Akkulaufzeit** entscheidet der Schlafstrom des Bretts (Regler, LED: messen); ein Tastendruck kostet etwa 0,3-1 s bei rund 60 mA.

Beispiele: `espnow_receiver.tc`, `espnow_sender_test.tc` (Umlaufzeit in ms), `espnow_button_node.tc`. Kopf: `include/xdrv_124_tinyc_espnow.h`.

### Hardware-Impulszähler (PCNT): Radgeber und Durchflussmesser neben Störungen

Die Zähler von Tasmota (`Counter1..4`) zählen in einem GPIO-Interrupt und können nur in **Millisekunden** entprellen. Ein Getriebemotor mit Geber liefert 2000..5000 Impulse pro Sekunde, eine solche Entprellung kann einen Impuls nicht von einer Spitze unterscheiden, die das Motor-PWM in die Geberleitung einkoppelt (WAVE ROVER, 13.11.2026: die Zähler liefen auf voller Geschwindigkeit, obwohl das Rad festgehalten wurde). Der **PCNT** des ESP32 zählt in Hardware, kostet keine VM-Zeit und ignoriert jeden Impuls, der kürzer als eine vorgegebene Zeit ist.

| Funktion | Beschreibung |
|---|---|
| `int pcntBegin(unit, pinA, pinB, filter_ns)` | Zählen an `pinA` starten. `pinB < 0`: **ein Kanal**, die steigenden Flanken von `pinA` werden gezählt. `pinB >= 0`: **Quadratur** mit `pinB` (vierfache Auflösung, der Zähler läuft rückwärts, wenn die Richtung wechselt). `filter_ns` = kürzere Impulse werden ignoriert (0 = kein Filter; die Hardware-Grenze liegt bei etwa **12 000 ns**, ein größerer Wert wird gekappt). `unit` 0..3. Antwort 1, oder 0, wenn Einheit oder Pin ungültig sind, ein Pin von Tasmota belegt ist oder der Chip keinen PCNT hat (ESP32-C3, ESP8266, `-DTINYC_NO_PCNT`) |
| `int pcntRead(unit)` | Der Zählerstand als 32-Bit-Zahl (der Hardware-Zähler hat 16 Bit, der Treiber addiert den Überlauf). 0, wenn die Einheit nicht läuft |
| `int pcntClear(unit)` | Zähler := 0 |
| `int pcntEnd(unit)` | Einheit und Pins freigeben. Die Einheiten eines Slots werden auch beim Anhalten oder Entladen des Slots freigegeben |

Die Pins müssen in Tasmota **frei** sein (dieselbe Regel wie bei `pinMode()`): `Gpio34 0`, nicht `Gpio34 352` (das ist `Counter1`), danach `Restart 1`. Der Pull-up ist eingeschaltet (GPIO34..39 haben keinen, dort einen externen verwenden). Die Radgeber-Bibliothek `common/wheel_enc.tc` benutzt es mit `ENC_PCNT 1`.

```c
int main() {
    if (pcntBegin(0, 34, -1, 3000) == 0) { addLog("PCNT failed"); }    // ein Kanal an GPIO34, Spitzen unter 3 us werden ignoriert
    return 0;
}
void EverySecond() { addLog("ticks %d", pcntRead(0)); }
```

### TCP-Server

Einen TCP-Stream-Server starten, um eingehende Verbindungen anzunehmen. Es wird nur ein Client gleichzeitig bedient.

| Funktion | Beschreibung |
|----------|--------------|
| `int tcpServer(int port)` | TCP-Server auf `port` starten. Gibt 0=ok, -1=Fehler, -2=kein Netzwerk zurück |
| `tcpClose()` | TCP-Server schließen und Client trennen |
| `int tcpAvailable()` | Wartenden Client annehmen und verfügbare Bytes zurückgeben |
| `int tcpRead(char buf[])` | String vom TCP-Client in `buf` lesen. Gibt gelesene Bytes zurück |
| `tcpWrite(char str[])` | String an TCP-Client senden |
| `int tcpReadArray(int arr[])` | Verfügbare Bytes in Int-Array lesen (ein Byte pro Element). Gibt Anzahl zurück |
| `tcpWriteArray(int arr[], int num)` | `num` Array-Elemente als uint8-Bytes an TCP-Client senden |
| `tcpWriteArray(int arr[], int num, int type)` | Mit Typ senden: 0=uint8, 1=uint16 BE, 2=sint16 BE, 3=float BE |

**Beispiel — Einfacher TCP-Echo-Server:**
```c
char buf[128];

void main() {
    tcpServer(8888);   // auf Port 8888 horchen
}

void Every50ms() {
    int n = tcpAvailable();  // Client annehmen + pruefen
    if (n > 0) {
        tcpRead(buf);        // eingehenden String lesen
        tcpWrite(buf);       // zuruecksenden
    }
}
```

**Beispiel — Binäre Datenübertragung:**
```c
int data[100];

void main() {
    tcpServer(9000);
}

void EverySecond() {
    int n = tcpAvailable();
    if (n > 0) {
        // Rohdaten in Array lesen
        int count = tcpReadArray(data);
        print(count);
        // als uint16 Big-Endian zuruecksenden
        tcpWriteArray(data, count, 1);
    }
}
```

### TCP-Client

Ausgehende TCP-Verbindungen zu entfernten Hosts öffnen. Bis zu **4 parallele Client-Slots** werden unterstützt; ein Selektor wählt den aktiven Slot, alle Lese/Schreib-Aufrufe arbeiten auf diesem Slot. Slot 0 fällt zusätzlich auf den vom `tcpServer()` angenommenen Client zurück, sodass dieselben `tcpRead`/`tcpWrite`/`tcpAvailable`-Aufrufe für beide Rollen funktionieren.

| Funktion | Beschreibung |
|----------|-------------|
| `int tcpConnect("host", port)` | TCP-Verbindung vom aktiven Slot zu `host:port` öffnen. Gibt 0=verbunden, -1=Fehler, -2=kein Netzwerk zurück |
| `int tcpConnect(char host[], port)` | Dasselbe mit char-Array als Host (IP oder DNS-Name) statt Literal |
| `tcpConnectTimeout(int ms)` | Begrenzen, wie lange **nachfolgende** ausgehende Verbindungen dauern dürfen (`tcpConnect` sowie die `httpGet`/`httpPost`-Familie). `ms=0` stellt die Vorgabe des WiFiClient wieder her. Ohne das blockiert ein nicht erreichbarer Host rund 75 s im LwIP-Verbindungszeitlimit — das löst den Task-Watchdog aus und stürzt das Gerät ab. Vor dem Abklopfen möglicherweise ausgeschalteter Hosts also z. B. `tcpConnectTimeout(2000)` setzen. |
| `int tcpConnected()` | Gibt 1 zurück, wenn der aktive Slot eine offene Verbindung hat, sonst 0 |
| `tcpDisconnect()` | Client-Verbindung des aktiven Slots schließen |
| `tcpSelect(int slot)` | Aktiven Client-Slot wählen (0–3) **dieses Programms** (jeder Slot und jeder `spawnTask`-Worker hat seine eigene Auswahl, Vorgabe 0). Alle nachfolgenden Client-Aufrufe dieses Programms zielen darauf. ⚠️ Nur die *Auswahl* gilt je Programm: die Verbindungen selbst sind **für alle Slots gemeinsam**, zwei Programme mit derselben Nummer reißen sich gegenseitig die Verbindung ab (jedes `tcpConnect` schließt, was auf dem Platz lag). Jedes Programm braucht eigene Nummern. Ein `tcpConnect` auf einem noch verbundenen Platz schreibt `TCC: tcpConnect on client[N] that is still connected` ins Log |

**Hinweise:**
- `tcpRead(buf)`, `tcpWrite(buf)`, `tcpAvailable()`, `tcpReadArray()`, `tcpWriteArray()` arbeiten alle auf dem **aktiven** Slot. Mit `tcpSelect(n)` umschalten.
- `tcpWrite()` benötigt weiterhin ein `char[]` — String-Literale werden nicht akzeptiert (`char msg[] = "hello\n"; tcpWrite(msg);`).
- Slot 0 ist speziell: Wenn kein ausgehender Client auf Slot 0 offen ist, fällt er transparent auf den Server-Client von `tcpServer()` zurück. Bestehende Nur-Server-Skripte laufen unverändert weiter.
- Verbindungen sind im Wesentlichen nicht-blockierend, haben aber einen kurzen Socket-Timeout — ein fehlgeschlagenes `tcpConnect()` kehrt schnell mit -1 zurück.

**Beispiel — Periodischer TCP-Client mit Heartbeat:**
```c
char rxbuf[128];
char msg[]  = "ping\n";

void EverySecond() {
    tcpSelect(0);                          // aktiver Slot = 0
    if (!tcpConnected()) {
        int r = tcpConnect("192.168.1.50", 1234);
        if (r != 0) { return; }            // naechsten Tick erneut versuchen
    }
    tcpWrite(msg);
    delay(150);                            // dem Server Zeit zum Antworten geben
    if (tcpAvailable() > 0) {
        int n = tcpRead(rxbuf);
        print(n);                          // z.B. 24 Bytes echo zurueck
    }
}

void OnExit() {
    tcpDisconnect();                       // beim Skript-Stopp sauber aufraeumen
}
```

**Beispiel — Zwei unabhängige TCP-Clients parallel:**
```c
char buf[128];
char hello[] = "hello\n";

void main() {
    tcpSelect(0);
    tcpConnect("10.0.0.10", 9000);         // Slot 0 → Metrik-Server

    tcpSelect(1);
    tcpConnect("10.0.0.11", 9001);         // Slot 1 → Befehls-Server
}

void EverySecond() {
    // Heartbeat auf Slot 0 senden
    tcpSelect(0);
    if (tcpConnected()) { tcpWrite(hello); }

    // Antworten auf Slot 1 abfragen
    tcpSelect(1);
    if (tcpConnected() && tcpAvailable() > 0) {
        tcpRead(buf);
        // Befehl in buf verarbeiten...
    }
}
```

#### TCP-Client Tuning *(seit 1.5.1)*

Vier Per-Slot-Helfer für produktive TCP-Verbindungen. Alle arbeiten
auf dem **aktuell ausgewählten** Slot — also vorher `tcpSelect(N)`
aufrufen. Lösen das wiederkehrende Idle-Disconnect-Problem
(SMA / Solar-Edge / Powerwall) und die Modbus-TCP Request-Response-
Standardroutine.

| Funktion | Beschreibung |
|----------|-------------|
| `int tcpKeepalive(int idle_sec, int intvl_sec, int count)` | SO_KEEPALIVE auf dem aktiven Slot aktivieren und TCP_KEEPIDLE / KEEPINTVL / KEEPCNT via setsockopt setzen. Returns 1=ok, 0=err. Typisch SMA Tripower: `tcpKeepalive(30, 10, 3)` — nach 30 s idle bis zu 3 Probes im 10 s-Abstand bevor TCP als tot deklariert wird. Löst das "Peer schließt Verbindung nach 60 s Idle"-Pattern. |
| `tcpNoDelay(int on)` | Nagle-Algorithmus auf dem aktiven Slot umschalten. `tcpConnect()` setzt bereits `setNoDelay(true)` — dieser Aufruf reaktiviert Nagle z.B. für Bulk-Transfers. |
| `int tcpDisconnectReason()` | Letzter Disconnect-Grund: 0=NEVER, 1=CONNECTED (offen), 2=PEER_CLOSED (FIN), 3=TIMEOUT, 4=NETWORK, 5=USER_CLOSED. Erlaubt Watchdog-Logik die RST/FIN von Netzwerk-Fehlern unterscheidet. |
| `int tcpTransact(char req[], int req_len, char resp[], int resp_max, int timeout_ms)` | Atomisches write-and-await-reply auf dem aktiven Slot — fasst `tcpWriteArray + poll-tcpAvailable + tcpReadArray` in einen Syscall. Returns Bytes empfangen (alle sofort verfügbaren bis `resp_max`); -1 Timeout; -2 nicht verbunden oder Peer hat während des Wartens FIN gesendet (`tcpDisconnectReason()` zeigt PEER_CLOSED); -3 ungültige Argumente. Hält `vm_mutex` für die gesamte Wartezeit — gedacht für `spawnTask`-Worker. Geeignet für Protokolle deren Antwort in einem TCP-Segment passt (Modbus-TCP, <=256 B). |

**Beispiel — Modbus-TCP-Polling mit einem Roundtrip pro Sekunde:**
```c
char req[12]  = {0,1, 0,0, 0,6,  1, 3, 0,0x10, 0,4};  // FC03 4 Register lesen
char resp[260];

void main() {
    tcpSelect(0);
    tcpConnect("192.168.1.50", 502);
    tcpKeepalive(30, 10, 3);                  // SMA-Style Keep-Alive
}

void EverySecond() {
    tcpSelect(0);
    int n = tcpTransact(req, 12, resp, 260, 200);   // <=200 ms
    if (n > 0) {
        // resp[0..n-1] = MBAP Header + FC03 Antwort
    } else if (n == -2) {
        int reason = tcpDisconnectReason();
        if (reason == 2 || reason == 4) tcpConnect("192.168.1.50", 502);
    }
}
```

Vorgefertigte Helfer `mbFC03/04/06/16` in `examples/common/modbus_lib.tc`.

### Konfigurationsdateien: `common/cfg.tc`

Ein Leser für `Schluessel=Wert`-Dateien (`.cfg`, und `.secret`-Dateien für Passwörter, siehe *Geschützte Dateien*), in reinem TinyC (keine Firmware-Änderung; Idee und Anforderungen von mi-hol, Diskussion #139).

```c
#include "cfg.tc"
char host[32];
int r = cfgGetT("/ftp.cfg", "HOST", "IP4", host, 32);      // das PROGRAMM legt den Typ fest
if (r != 0) { char m[64]; cfgErrText(r, m); addLog(m); }    // r < 0 = CFG_E_*, cfgErrLine() = Zeile des Fehlers
```

| Aufruf | Bedeutung |
|---|---|
| `int cfgGet(Pfad, Schluessel, wert, vmax)` | Wert zu `Schluessel`, ohne Typprüfung. `0` = ok, `< 0` = Fehler |
| `int cfgGetT(Pfad, Schluessel, Typ, wert, vmax)` | dasselbe, der Wert muss zu `Typ` passen: `"IP4"`, `"IP6"`, `"HOST"`, `"ADDR"` (eins der drei), `"PORT"` (1..65535), `"FTP-DIR"` |
| `cfgMaxSize(n)` | eine Datei über `n` Byte vor dem Lesen ablehnen (Fehler `-11`); `0` = keine Grenze (Vorgabe) |
| `int cfgErrLine()` | Zeilennummer (1 = erste) des letzten Fehlers, `0` = keine |
| `cfgErrText(code, out[])` | Fehlertext zu einem Code, mit Zeilennummer |

Dateiformat: Zeilen mit `// Kommentar`, `SCHLUESSEL=Wert`, optional `SCHLUESSEL[TYP]=Wert`, ein Wert mit Leerzeichen in `"..."` (`""` darin ist ein Anführungszeichen). Der Schlüssel steht in Spalte 0; Schlüssel ignorieren die Groß-/Kleinschreibung bei ASCII; eine Zeile hat höchstens 255 Zeichen und muss gültiges UTF-8 sein; von einem doppelten Schlüssel zählt der erste. **Bei jedem Aufruf wird die ganze Datei geprüft**, eine kaputte Zeile irgendwo ist also ein Fehler. Es gilt der Typ, den das Programm nennt; ein abweichendes `[TYP]`-Etikett in der Datei ist `CFG_E_LABEL` (die Datei kann die Prüfung verschärfen, nie abschalten). Fehlercodes: `-1` keine Datei, `-2` Zeile zu lang, `-3` Anführungszeichen, `-4` Schlüssel fehlt, `-5` Wert passt nicht zum Typ, `-6` Etikett weicht ab, `-7` Syntax, `-8` Puffer zu klein, `-9` unbekannter Typ, `-10` kein UTF-8, `-11` Datei größer als `cfgMaxSize()` erlaubt. `HOST` folgt RFC 1123 (Teile aus Buchstaben, Ziffern und `-`, kein Punkt am Ende, kein Unterstrich), der letzte Teil darf nicht nur aus Ziffern bestehen, `256.1.1.1` ist also kein Rechnername; `IP6` nimmt die Textform mit einem `::` und IPv4-Ende (`::ffff:1.2.3.4`), ohne Zone und ohne Klammern. Die Arbeitspuffer sind `byte[]` (zusammen 672 Byte, ein `char[]` bräuchte je Slot das Vierfache); `wert` bleibt `char[]`, ein `byte[]` geht auch (der Compiler warnt). Braucht Firmware 1.6.89. Selbsttest: `examples/cfg_test.tc` (140 Fälle).

### Raw-TLS-Client (HTTPS)

**Nur ESP32.** Ein roher TLS-Socket (leichtgewichtiges BearSSL, eine Verbindung zur Zeit) — du sprichst HTTPS selbst: Anfrage schreiben, Statuszeile / Header / Body lesen. Dafür gedacht, wenn `httpGet` zu hoch-level ist: OAuth-Redirect+Cookie-Abläufe, eigenes Signieren von Anfragen (z.B. ein API-"Stamp"), oder jedes Protokoll, bei dem du die rohe Antwort brauchst. Alles bleibt im `.tcb` — eine Cloud-API die sich ändert ist ein `tc_upload`, kein Firmware-Reflash.

> ⚠️ Handshake und Lesevorgänge **blockieren** (ein TLS-Handshake dauert 1–3 s). Diese aus einer **TaskLoop** aufrufen, nie aus `EverySecond`/`Command` (dort hielten sie die Slot-Mutex wie ein langsames `httpGet`).

| Funktion | Beschreibung |
|----------|--------------|
| `int tlsConnect(host, port)` | DNS + TLS-Connect (SNI aus `host`); `0`=ok, `-1`=Fehler. `host` = Literal oder `char[]` |
| `int tlsWrite(char req[])` | Anfrage-String schreiben; gibt geschriebene Bytes zurück, `-1` wenn nicht verbunden |
| `int tlsReadLine(char buf[])` | Eine Zeile lesen (bis `\n`, entfernt `\r`) nach `buf`; Länge, `-1` wenn keine. Für Statuszeile + Header |
| `int tlsRead(char buf[], int maxbytes)` | Bis zu `maxbytes` rohe Bytes nach `buf` lesen; Anzahl. Für den Body |
| `int tlsAvailable()` | Verfügbare Bytes |
| `int tlsConnected()` | `1` wenn verbunden |
| `void tlsStop()` | Schließen + TLS-Client freigeben |
| `int base64Enc(char in[], int inlen, char out[])` | `inlen` Bytes aus `in[]` Base64-kodieren nach `out[]` (binärsicher — für Signieren / Basic-Auth); kodierte Länge |

Zertifikatsprüfung ist aus (`setInsecure`, wie beim Scripter-httpsget). Empfangspuffer 8 KB; mit `#define TC_TLS_RX_BUF 16709` in der `user_config_override.h` erhöhen, falls ein Server größere TLS-Records schickt (`TC_TLS_TX_BUF` und `TC_TLS_IDLE_MS` lassen sich genauso überschreiben).

**Beispiel — GET https://example.com/ (auf Hardware bewiesen):**
```c
char sline[200];
char body[300];

void doFetch() {
    if (tlsConnect("example.com", 443) != 0) { addLog("TLS connect fail"); return; }
    char req[160];
    sprintf(req, "GET / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n");
    tlsWrite(req);
    tlsReadLine(sline);                       // "HTTP/1.1 200 OK"
    int ok = (strFind(sline, "200") >= 0);
    int n = 1;
    while (n > 0) { n = tlsReadLine(body); }  // Header bis zur Leerzeile ueberspringen
    int len = tlsRead(body, 250);             // erster Teil des Body
    tlsStop();
    addLog("TLS: ok200=%d len=%d", ok, len);
}

void TaskLoop() {                             // TLS-I/O ausserhalb der Main-Loop
    doFetch();
    while (1) { delay(60000); }
}
```

### MQTT Abonnieren / Publizieren

MQTT-Topics abonnieren und auf eingehende Nachrichten reagieren oder beliebige
Payloads publizieren. MQTT gehört zum Kern von Tasmota — es gibt nichts
einzuschalten.

> ⚠️ Bis 1.6.51 standen diese Aufrufe hinter `#ifdef USE_MQTT`, und diesen
> Schalter gibt es seit Tasmota 3.1.13 (Januar 2017) nicht mehr, seit MQTT zum
> Kern wurde. Das Gate hat also nicht "abgeschaltetes MQTT abgefangen", sondern
> die MQTT-Syscalls aus JEDEM Bau entfernt — `mqttPublish()` lieferte immer -1
> (Hans, 2026-08-18).

| Funktion | Beschreibung |
|----------|-------------|
| `int mqttSubscribe("topic")` | `topic` abonnieren. Gibt Abo-Slot (0–9) bei Erfolg zurück, -1 bei Fehler (kein freier Slot, Broker offline) |
| `int mqttSubscribe(char topic[])` | Dasselbe mit char-Array als Topic (zur Laufzeit gebaut) |
| `int mqttUnsubscribe("topic")` | Zuvor abonniertes Topic abbestellen. Gibt 0=ok, -1=nicht gefunden zurück |
| `mqttPublish("topic", "payload")` | `payload` auf `topic` publizieren |
| `mqttPublish(char topic[], char payload[])` | Dasselbe mit zur Laufzeit gebauten Zeichenketten — etwa einem Topic, das den Gerätenamen trägt |
| `mqttPublish(topic, payload, stufe)` | …und mit Log-Stufe: **0 = still**, 2 = Info (wie die anderen Formen), 3 = nur bei `weblog 3` |

Rückgabe: `0` gesendet, `-1` Argumente falsch, **`-2` MQTT ist am Gerät
abgeschaltet** (`SetOption3`, Vorgabe aus `MQTT_USE`). Dann verwirft Tasmota die
Nachricht und beantwortet überhaupt keinen MQTT-Befehl mehr — `MqttHost` meldet
`Unknown`.

**Hinweise:**
- Bis zu **10 Abonnements** pro VM, Topic maximal **128 Zeichen**.
- Wildcard `'#'` wird ausschließlich als **Präfix-Match am Ende** unterstützt (`"sensors/#"` matcht `sensors/temp`, `sensors/humi/1` usw.). MQTTs `+`-Single-Level-Wildcard wird nicht unterstützt.
- Passende Topics lösen den `OnMqttData(char topic[], char payload[])` Callback aus. Beide Strings werden für die Dauer des Callbacks in den VM-Heap kopiert.
- Abonnements bleiben über `TinyCRun`-Neuladen desselben Slots erhalten. `mqttUnsubscribe()` in `OnExit()` aufrufen, wenn bei Neustart eine saubere Basis gewünscht ist.
- Abonnements werden bei Reconnect automatisch neu an den Broker gesendet (über `FUNC_MQTT_SUBSCRIBE`, das Tasmota bei jeder Verbindung aufruft; `FUNC_MQTT_INIT` kommt nur bei der ersten Verbindung nach dem Start).
- **Alle paar Sekunden publizieren?** Dann die Log-Stufe nehmen. Ein Regler, der
  seinen Sollwert alle 5 s schickt, schreibt bei der Vorgabe `weblog 2` alle 5 s
  zwei Konsolenzeilen — und wer den Log herunterdreht, verliert alles andere mit.
  `mqttPublish(topic, wert, 0)` publiziert und sagt nichts. Topic maximal **128**
  Zeichen, Nutzlast **512** — länger wird abgeschnitten, nicht abgewiesen.
- Die Drei-Argument-Form und jede Form mit einer Laufzeit-Zeichenkette brauchen
  **Firmware-ABI 24**. Zwei Literale erzeugen weiter den alten Syscall und laufen
  auf jeder Firmware.
- ⚠️ Der Umweg über den **Befehl** `Publish` (`tasmCmd`) ist etwas anderes:
  `CmndPublish` übernimmt das Topic wörtlich (nur `#`→Leerzeichen), `%topic%`
  wird also **nicht** ersetzt — ein Abonnent abonniert brav die Zeichenkette
  `stat/%topic%/…` (Hans, 2026-08-18). Mit `mqttPublish()` braucht es den Umweg
  jetzt nicht mehr.

**Beispiel — Fernsteuerung via MQTT:**
```c
char reply[64];

void main() {
    mqttSubscribe("cmnd/room1/#");         // Wildcard-Praefix
    mqttSubscribe("home/heartbeat");       // exakter Match
}

void OnMqttData(char topic[], char payload[]) {
    if (strcmp(topic, "home/heartbeat") == 0) {
        mqttPublish("stat/room1/alive", "ok");
        return;
    }
    // cmnd/room1/light → GPIO umschalten etc.
    sprintf(reply, "got %s = %s", topic, payload);
    addLogLevel(2, reply);
}

void OnExit() {
    mqttUnsubscribe("cmnd/room1/#");
    mqttUnsubscribe("home/heartbeat");
}
```

### mDNS-Dienstankündigung

Das Gerät als mDNS-Dienst im lokalen Netzwerk registrieren, um Geräteemulation zu ermöglichen (Everhome ecotracker, Shelly oder benutzerdefinierte Dienste).

| Funktion | Beschreibung |
|----------|-------------|
| `int mdnsRegister("name", "mac", "type")` | mDNS-Responder starten und Dienst ankündigen. Gibt 0 bei Erfolg zurück |

**Parameter (alle Zeichenketten-Literale):**
- **name** — Hostname-Präfix. Verwenden Sie `"-"` für Tasmota's Standard-Hostname, oder ein benutzerdefiniertes Präfix (MAC wird automatisch angefügt)
- **mac** — MAC-Adresse. Verwenden Sie `"-"` für die eigene MAC des Geräts (Kleinbuchstaben, ohne Doppelpunkte), oder geben Sie eine benutzerdefinierte Zeichenkette an
- **type** — Diensttyp: `"everhome"` (ecotracker), `"shelly"` oder ein beliebiger benutzerdefinierter Dienstname

**Eingebaute Emulationstypen:**
- `"everhome"` — registriert `_everhome._tcp` mit IP-, Serial-, Productid-TXT-Einträgen
- `"shelly"` — registriert `_http._tcp` und `_shelly._tcp` mit Firmware-Metadaten-TXT-Einträgen
- Jede andere Zeichenkette — registriert `_<type>._tcp` mit IP- und Serial-TXT-Einträgen

**Beispiel — Everhome-Ecotracker-Emulation:**
```c
int main() {
    mdnsRegister("ecotracker-", "-", "everhome");
    return 0;
}
```

Dies entspricht Scripter's `mdnsRegister("ecotracker-", "-", "everhome")`.

### WebUI-Widgets

Interaktive Dashboards mit Widget-Funktionen erstellen. Widgets können an zwei Stellen erscheinen:

1. **Dedizierte `/tc_ui`-Seite** — verwenden Sie den `WebUI()`-Callback
2. **Tasmota-Hauptseite** (Sensorbereich) — verwenden Sie den `WebCall()`-Callback

Beide Callbacks verwenden die gleichen Widget-Funktionen.

| Funktion | Beschreibung |
|----------|-------------|
| `webButton(var, "label")` | Momentane Aktions-Schaltfläche — setzt `var` bei Klick auf 1 (Skript liest, handelt, setzt auf 0 zurück). Kein EIN/AUS-Zusatz. Optionales `"Idle\|Active"`-Label zeigt den `Active`-Text ~2,5 s als Klick-Bestätigung, dann zurück (generisches ✓ ohne `\|`) |
| `webToggle(var, "label")` | Rastende Ein/Aus-Schaltfläche (0/1) — **grün wenn `var`≠0, grau wenn 0**, Klick schaltet um. Optionales `"Ein\|Aus"`-Label zeigt verschiedenen Text/Emoji je Zustand (z.B. `"💡 An\|🌙 Aus"`); ohne `\|` → gleicher Text, nur Farbe |
| `webSlider(var, min, max, "label")` | Bereichsregler — ziehen zum Einstellen des Werts |
| `webButtonV(var, char label[])` | Wie `webButton`, aber die Beschriftung stammt aus einem **zur Laufzeit** erzeugten `char[]` statt aus einem Literal — für Knöpfe, deren Text erst im Betrieb entsteht. Die optionale Aufteilung `"Ruhe\|Aktiv"` gilt genauso. |
| `webSliderV(var, min, max, char label[])` | Wie `webSlider`, mit Beschriftung aus einem `char[]` zur Laufzeit. |
| `int varIdx(var)` | Liefert die slot-kodierte **Widget-Nummer** von `var` — die Zahl, die das erzeugte JavaScript `tcbtn(...)` / `seva(...)` verwendet. Nur nötig, wenn man Widget-HTML von Hand mit `webSend` schreibt statt die `web*`-Helfer zu nutzen, damit das selbstgebaute Bedienelement die richtige Variable anspricht. |
| `webCheckbox(var, "label")` | Kontrollkästchen (0/1) — Aktivieren/Deaktivieren schaltet um |
| `webText(chararray, maxlen, "label")` | Texteingabe — Zeichenkettenvariable bearbeiten |
| `webNumber(var, min, max, "label")` | Zahleneingabe mit Min/Max-Grenzen |
| `webPulldown(var, "label", "opt0\|opt1\|opt2")` | Dropdown-Auswahl mit Beschriftung — Pipe-getrennte Optionen, 0-basierter Index. `"@getfreepins"` als Optionen zeigt verfügbare GPIO-Pins |
| `webRepoPulldown(var, "label", "json_url", "index_key", "/ziel")` | Dropdown, das aus einem entfernten **Repository-JSON** gefüllt wird (`{ "<index_key>": [ {"label":..,"filename":..}, .. ] }`). Wählt `var` vor, schreibt bei Änderung den gewählten **Schlüssel** zurück und lädt (wenn `/ziel` nicht leer ist) die gewählte Datei herunter und speichert sie unter `/ziel` auf dem Gerät. Praktisch, um einen Zähler-Deskriptor oder ein Beispiel aus einem Online-Index zu wählen. Der Schlüssel eines Eintrags ist sein optionales `"id"` (eine ganze Zahl), sonst seine Position in der Liste — so verschiebt eine beliebig sortierte Liste mit Gruppenüberschriften oder eingefügten Einträgen nicht, was Geräte gespeichert haben; vor dem Umsortieren jedem Eintrag seine bisherige Position als `id` geben, und eine `id` nie wiederverwenden. Ein Eintrag mit leerem `filename` ist eine Überschrift: sichtbar, aber nicht wählbar (als vorgewählter Wert bleibt er möglich) — es sei denn, er trägt `"keep": 1`: dann ist er wählbar und lädt nichts herunter, nur sein Schlüssel wird gespeichert ("keiner aus der Liste, ich behalte meine eigene Datei"). |
| `webRadio(var, "opt0\|opt1\|opt2")` | Optionsschaltflächengruppe — Pipe-getrennte Optionen, 0-basierter Index |
| `webTime(var, "label")` | Zeitauswahl (HH:MM) — gespeichert als HHMM-Ganzzahl (z.B. 1430 = 14:30) |
| `webPageLabel(page, "label")` | Seite 0–5 mit einer Schaltflächenbeschriftung auf der Hauptseite registrieren |
| `int webPage()` | Gibt die aktuelle Seitennummer zurück, die gerendert wird (in `WebUI()` zur Verzweigung verwenden) |
| `webConsoleButton("/url", "label")` | Schaltfläche im Tasmota-Utilities-Menü registrieren (max 4). Navigiert zu URL bei Klick |
| `webCard(on)` | Pro-Slot-Schalter für den **Karten-Rahmen** auf der Hauptseite (siehe unten). Standard ein; `webCard(0)` in `main()` rendert die Hauptseiten-Zeilen dieses Skripts ohne Rahmen |

Das erste Argument der Widget-Funktionen ist immer eine **globale Variable**, die das Widget liest und in die es schreibt. Der Compiler übergibt automatisch die Adresse der Variable an den Syscall.

**Beispiel — Widgets auf der Hauptseite:**
```c
int relay;
int brightness;

void WebCall() {
    webToggle(relay, "Power");
    webSlider(brightness, 0, 100, "Brightness");
}
```

**Karten pro Skript (Hauptseite).** Wenn mehrere Skripte gleichzeitig Widgets auf der Hauptseite rendern, wird die `WebCall()`-Ausgabe jedes Skripts automatisch in eine eigene Karte gerahmt — ein umrandeter Kasten mit einer `slot N`-Beschriftung und einem Abstand zwischen den Karten — sodass die Apps optisch getrennt sind statt ineinanderzulaufen. Das ist **standardmäßig ein**; kein Code nötig. Um ein Skript auszunehmen und seine Zeilen ohne Rahmen darzustellen (die Optik vor den Karten), rufen Sie `webCard(0)` einmal in `main()` auf:

```c
void main() {
    webCard(0);   // Hauptseiten-Zeilen dieses Skripts ohne Karten-Rahmen
}
```

Die Einstellung gilt pro Slot, die anderen Skripte behalten ihre Karten. (Benötigt Firmware mit Syscall-ABI ≥ 16.)

**Beispiel — Mehrere Seiten mit benutzerdefinierten Schaltflächen:**

Bis zu 6 Seiten können mit `webPageLabel()` registriert werden. Jede erstellt eine Schaltfläche auf der Tasmota-Hauptseite. Verwenden Sie `webPage()` innerhalb von `WebUI()`, um verschiedene Widgets pro Seite zu rendern.

```c
int power;
int brightness;
int mode;
int alarm_time;
char devname[32];

void WebUI() {
    int page = webPage();
    if (page == 0) {
        webToggle(power, "Power");
        webSlider(brightness, 0, 100, "Brightness");
        webPulldown(mode, "Mode", "Off|Auto|Manual");
    }
    if (page == 1) {
        webTime(alarm_time, "Wake-up Time");
        webText(devname, 32, "Device Name");
    }
}

int main() {
    webPageLabel(0, "Controls");   // erste Schaltflaeche auf der Hauptseite
    webPageLabel(1, "Settings");   // zweite Schaltflaeche auf der Hauptseite
    return 0;
}
```

Wenn kein `webPageLabel()` aufgerufen wird, aber `WebUI()` existiert, erscheint eine einzelne "TinyC UI"-Schaltfläche.

**Funktionsweise:**
1. `WebCall()` rendert Widgets im Sensorbereich der Tasmota-Hauptseite
2. `WebUI()` rendert Widgets auf dedizierten Seiten unter `http://<device>/tc_ui?p=N`
3. `webPageLabel(N, "text")` registriert Seite N (0–5) mit einer Schaltfläche auf der Hauptseite
4. `webPage()` gibt die aktuelle Seitennummer zurück, damit `WebUI()` verschiedene Widgets anzeigen kann
5. Wenn Sie einen Regler bewegen / eine Schaltfläche klicken, sendet JavaScript den neuen Wert per AJAX
6. Der Server schreibt den Wert direkt in die TinyC-globale Variable
7. Die Seite aktualisiert sich automatisch, um den aktualisierten Zustand anzuzeigen
8. Text- und Zahleneingaben pausieren die automatische Aktualisierung während der Bearbeitung (wird bei Fokusverlust fortgesetzt)

### WebChart — Automatische Google Charts

`WebChart()` rendert Google Charts auf der Tasmota-Hauptseite mit einem einzigen Funktionsaufruf pro Datenserie. Die Google Charts-Bibliothek und das gesamte JavaScript werden automatisch generiert.

```c
void WebChart(int type, "title", "unit", int color, int pos, int count,
              float array[], int decimals, int interval, float ymin, float ymax)
```

| Parameter | Beschreibung |
|-----------|-------------|
| `type` | Diagrammtyp: `0` = Liniendiagramm, `1` = Säulendiagramm |
| `"title"` | Diagrammtitel (String-Literal). Leer `""` = Serie zum vorherigen Diagramm hinzufügen |
| `"unit"` | Y-Achsen-Einheit (String-Literal, z.B. `"°C"`, `"%"`, `"m/s"`) |
| `color` | Linien-/Balkenfarbe als Hex-RGB (z.B. `0xe74c3c` für Rot) |
| `pos` | Aktuelle Schreibposition im Ringpuffer |
| `count` | Anzahl gültiger Datenpunkte (≤ Array-Größe) |
| `array` | Ringpuffer mit den Daten: `float[]`, oder ein gepacktes `byte[]` mit `WebChartQ()` davor (siehe *Gepackte Messwerte*) |
| `decimals` | Anzahl Dezimalstellen für Datenwerte (0–6) |
| `interval` | Minuten zwischen Datenpunkten (für X-Achsen-Zeitbeschriftung) |
| `ymin` | Y-Achsen-Minimum. Wenn `ymin >= ymax`, automatische Skalierung |
| `ymax` | Y-Achsen-Maximum. Wenn `ymin >= ymax`, automatische Skalierung |


**Wie die X-Achse beschriftet wird** *(Regel seit 1.6.61)*

Ein **Liniendiagramm** (`type` 0 / `'l'`) bekommt eine echte `datetime`-Achse im
Format `HH:MM` — daran ändert sich nichts.

Ein **Säulendiagramm** (`type` 1 / `'c'` / `'b'` / `'h'` / `'s'`) kann das nicht:
Google Charts verlangt dort Text-Kategorien. TinyC wählt das Format deshalb
selbst, und zwar nach der **Zeitspanne, die die Reihe abdeckt** — also
`(Anzahl - 1) x interval`:

| Spanne der Reihe | Beschriftung | typischer Fall |
|---|---|---|
| ≤ 36 h | `HH:MM` | 288 Säulen im 5-Minuten-Raster (Regen eines Tages) |
| ≤ 8 Tage | Wochentag (`Mo`, `Di`, …) | 7 Tagesbalken |
| darüber | `TT.MM.` | 31 Tagesbalken, 12 Monatsbalken |
| nur ein Punkt | leer | — |

⚠️ **Bis 1.6.60 entschied die Punktzahl, nicht die Spanne** — und „mehr als 7
Punkte" wurde dort als „mehr als eine Woche" gelesen. Ein 24-h-Regendiagramm mit
288 Säulen bekam damit **288-mal dasselbe Datum** an die Achse, und die Uhrzeit,
das einzige was man bei Regen wissen will, stand nirgends. Wer die alte
Beschriftung erwartet: alle bisherigen Formen behalten sie, nur der
Intraday-Fall wechselt von Datum auf Uhrzeit.

Ein gestapeltes Diagramm (`'s'`) mit mehr als 7 Punkten nummeriert stattdessen
durch (`0`, `1`, `2`, …) — das war und bleibt so.

**Chart-Konfiguration (optional, vor `WebChart()` aufrufen):**

| Funktion | Beschreibung |
|----------|-------------|
| `WebChartSize(int width, int height)` | Größe des Chart-`<div>` in Pixeln setzen (z. B. `640 × 200`). `0` für einen der Werte = Standard verwenden (seit 1.6.54: volle Containerbreite × 300 px). |
| `WebChartTimeBase(int minutes)` | Zeitbasis der X-Achse relativ zu „jetzt“ verschieben. `0` = an „jetzt“ verankert (Standard); negativ = in die Vergangenheit (z. B. `-1440` = vor 24 h). Nützlich, um das älteste Sample eines Ringpuffers an den linken Rand zu legen. |
| `WebChartQ(float scale, float offset)` | Die Messwerte des nächsten Diagramms als `wert = roh * scale + offset` deuten. **Einmalig** — gilt für genau das nächste `WebChart()` und wird danach wieder zurückgesetzt. Existiert, damit eine Reihe aus einem gepackten `byte[]` gespeist werden kann, bei einem Viertel des Speichers; siehe *Gepackte Messwerte* weiter unten. Ein `scale` von `0` wird abgelehnt (es würde das Diagramm auf eine Linie zusammenfallen lassen) und protokolliert. *(seit 1.6.60)* |
| `WebChartJS("…js…")` | JavaScript-Schnipsel an das **zuletzt erzeugte** Diagramm hängen — also **nach** dem `WebChart()`, zu dem er gehört. Er läuft im Zeichen-Kontext mit `dt` (Google `DataTable`), `o` (Optionen) und `el` (DOM-Element), nachdem die Standardoptionen gebaut sind und bevor gezeichnet wird. Entweder `o`/`dt` verändern und TinyC zeichnen lassen — oder selbst zeichnen und `o.done=1` setzen, dann entfällt das Standard-Zeichnen (damit ist jeder Diagrammtyp möglich). |

⚠️ `WebChartJS()` **weist zu, es hängt nicht an.** Zwei aufeinanderfolgende Aufrufe auf
dasselbe Diagramm überschreiben sich gegenseitig — der zweite gewinnt, der erste ist
wirkungslos, ohne Fehlermeldung. Wer Achsenformat *und* Nullpunkt setzen will, muss beides
in **einen** Aufruf packen.

⚠️ `ymin`/`ymax` sind gewöhnliche **Laufzeit-Floats**, keine Literale — eine Variable oder
ein Ausdruck ist erlaubt. Das ist mehr als eine Feinheit: es ist der Unterschied zwischen
„ich muss den Bereich beim Übersetzen kennen“ und „ich rechne ihn aus den Daten aus, die
ich gerade gesammelt habe“.

**Beispiel — 24h Wetterdaten:**
```c
#define NPTS 288       // 24h bei 5-Minuten-Intervallen
persist float h_temp[NPTS];
persist float h_hum[NPTS];
persist int h_pos = 0;
persist int h_count = 0;

void WebPage() {
    if (h_count < 1) return;
    WebChart(0, "Temperatur", "\u00b0C", 0xe74c3c, h_pos, h_count, h_temp, 1, 5, -20, 50);
    WebChart(0, "Luftfeuchte", "%",      0x3498db, h_pos, h_count, h_hum,  1, 5, 0, 100);
}
```

- **Fester Bereich** für Daten mit bekannten Grenzen (Luftfeuchte 0–100, UV-Index 0–12)
- **Auto-Skalierung** (`0, 0`) für Daten mit variablem Bereich (Helligkeit, Wind, Regen)
- Aufruf aus `WebPage()`-Callback — jeder Aufruf erzeugt eine Datenserie
- Mehrere Serien in einem Diagramm: erster Aufruf hat Titel, weitere verwenden `""` als Titel
- **Nullpunkt** verwenden, wenn der Leser **Balkenhöhen vergleichen** soll — siehe unten

#### Gepackte Messwerte — ein Diagramm aus einem `byte[]` *(seit 1.6.60)*

Der Ringpuffer eines Diagramms ist meist der größte einzelne Posten, den ein
Skript im Speicher hält, und ein `float` gibt vier Byte für eine Zahl aus, die
das Diagramm ohnehin auf eine Nachkommastelle rundet. Den Ring stattdessen als
gepacktes `byte[]` anlegen und `WebChartQ()` sagen, was ein rohes `0..255`
bedeutet:

```c
#define NPTS 288                  // 24 h im 5-Minuten-Raster

persist byte h_temp[NPTS];        // 288 Byte — als float[288] waeren es 1152
persist int  h_pos   = 0;
persist int  h_count = 0;

void TaskLoop() {
    int raw = (int)((temperature() + 40.0) * 2.0);   // 0,5 K je Schritt
    if (raw < 0)   { raw = 0; }
    if (raw > 255) { raw = 255; }
    h_temp[h_pos] = raw;
    h_pos = (h_pos + 1) % NPTS;
    if (h_count < NPTS) { h_count = h_count + 1; }
}

void WebPage() {
    if (h_count < 1) { return; }
    WebChartQ(0.5, -40.0);        // Wert = roh * 0,5 - 40  ->  -40,0 .. 87,5 °C
    WebChart(0, "Temperatur", "°C", 0xe74c3c, h_pos, h_count, h_temp, 1, 5, -20, 50);
}
```

Alles Übrige bleibt gleich — `pos`, `count` und die Ringrechnung wissen von der
Packung nichts. Ein Byte je Messwert reicht für 0,5 K über einen Bereich, den
kein Zimmerthermometer verlässt, und gezeichnet wird ohnehin mit einer
Nachkommastelle.

Skala und Versatz sind eine Zeile Rechnung: `scale = (max - min) / 255` und
`offset = min` für den Bereich, den man abdecken will.

| Größe | `WebChartQ` | Bereich | Schritt |
|---|---|---|---|
| Raum-/Außentemperatur | `WebChartQ(0.5, -40.0)` | -40 … 87,5 °C | 0,5 K |
| Nur Innentemperatur | `WebChartQ(0.2, 0.0)` | 0 … 51 °C | 0,2 K |
| Feuchte, SOC, jeder Prozentwert | `WebChartQ(0.4, 0.0)` | 0 … 102 % | 0,4 % |
| Hausleistung | `WebChartQ(40.0, 0.0)` | 0 … 10,2 kW | 40 W |

⚠️ **Vor dem Speichern begrenzen.** Ein Rohwert wird auf sein unterstes Byte
gekappt, nicht gesättigt — `h_temp[i] = 300` speichert 44. Ein Ausreißer
zeichnet also keine Spitze oben aus dem Bild heraus, sondern einen *plausibel
falschen* Wert weit unten. Das `if (raw > 255)`-Paar oben ist die ganze
Absicherung.

⚠️ `WebChartQ()` gilt nur für das **nächste** `WebChart()`. Das ist Absicht:
ein `WebChart()`-Aufruf ist eine Datenreihe, und zwei Byte-Reihen im selben
Diagramm brauchen meist verschiedene Skalen — jede bekommt ihr eigenes
`WebChartQ()` direkt darüber. Es verhält sich also *nicht* wie
`WebChartSize()`, das gesetzt bleibt.

Das Paar wirkt auch auf ein `float[]`, wo es eine schlichte Einheitenumrechnung
ist: `WebChartQ(0.001, 0.0)` zeichnet ein Watt-Array in Kilowatt, ohne ein
zweites Array für die umgerechnete Kopie.

⚠️ Ein `WebChart()` auf einem `byte[]` braucht **Firmware-ABI 25**, und der
Compiler stempelt das `.tcb` entsprechend — ein älteres Gerät weist es beim
Laden ab. Genau das ist der Zweck: die Packung reist als Kennbit an der
Array-Referenz mit, und eine Firmware, die das Bit nicht kennt, streift es ab
und liest die Bytes als Floats — sie zeichnet lautlos Unsinn, ohne dass ein
fehlender Syscall darauf zeigen würde. Ein `WebChart()` auf einem `float[]`
ist davon nicht betroffen und lädt weiterhin überall.

#### Nullpunkt bei unbekanntem Maximum

Die Auto-Skalierung legt die Achse um die Daten. Vier Werte von 11,3 / 11,4 / 10,5 / 9,2 kWh
bekommen so eine Achse von 9 bis 12, und der letzte Balken schrumpft zum Stummel. Das
Diagramm ist nicht falsch, aber es sagt auf den ersten Blick „am Montag fast nichts“, wo
der Montag tatsächlich 80 % des Freitags geliefert hat. Immer wenn der Leser **Höhen**
vergleicht statt Werte an der Achse abzulesen, muss die Achse bei null beginnen — und die
Obergrenze kennt man selten im Voraus.

Zwei Wege, beide ohne Firmware-Änderung:

**Das Minimum festnageln, das Maximum automatisch lassen** (eine Zeile, keine Rechnerei):
```c
WebChart(1, "Solar-Ertrag Prognose", "kWh", 0xf39c12, 0, vdays, f_yield, 1, 1440, 0.0, 0.0);
WebChartJS("o.vAxis.viewWindow={min:0}");     // NACH dem WebChart, zu dem es gehört
```
`WebChartJS()` läuft, nachdem die Standardoptionen gebaut sind und bevor gezeichnet wird —
es kann deshalb ein **halbes** Sichtfenster setzen. Das Paar `ymin`/`ymax` kann das nicht
ausdrücken: es gilt alles oder nichts (`ymin >= ymax` bedeutet automatisch). Bei einem
Diagramm mit **zwei** Y-Achsen stattdessen `o.vAxes[0].viewWindow={min:0}`.

**Oder die Grenze aus den Daten rechnen** — sinnvoll, wenn zusätzlich Luft nach oben oder
ein gerundeter Höchstwert gewünscht ist:
```c
float mx = 0.0;
int i = 0;
while (i < vdays) {
    if (f_yield[i] > mx) { mx = f_yield[i]; }
    i = i + 1;
}
if (mx <= 0.0) { mx = 1.0; }    // ⚠️ lauter Nullen ergäben sonst wieder ymin >= ymax = auto
WebChart(1, "Solar-Ertrag Prognose", "kWh", 0xf39c12, 0, vdays, f_yield, 1, 1440, 0.0, mx * 1.15);
```
Die Absicherung ist kein Formalismus: ein Prognose-Array, das noch leer ist, oder eine
Messung bei Nacht macht `mx` zu null, damit gilt `ymin >= ymax`, und das Diagramm fällt
still auf genau die Auto-Skalierung zurück, die man vermeiden wollte — ausgerechnet an dem
Tag, an dem die Daten am seltsamsten aussehen.

#### Diagrammgröße über mehrere Skripte hinweg

`WebChartSize(width, height)` setzt die Größe des Diagramm-`<div>`; `0` für einen der Werte
nimmt den Standard. Seit **1.6.54** ist der Standard `width:100%` × 300 px — also die
Kartenbreite und nicht mehr feste 960 px. Die festen 960 px machten auf dem Telefon jedes
Diagramm breiter als das Sichtfeld und die ganze Seite waagerecht schiebbar.

⚠️ **Es ist eine Einstellung je Seitenaufbau, nicht je Skript.** Sie wird einmal zu Beginn
jedes Hauptseiten-Aufbaus auf „nicht gesetzt“ zurückgestellt und wandert dann in
Slot-Reihenfolge weiter. Ein Skript, das sie nie aufruft, bekommt also **nicht** den
Standard — es erbt, was der *vorherige* Slot gesetzt hat, und dasselbe Skript erscheint
verschieden breit, je nachdem in welchem Slot es läuft und welche Nachbarn geladen sind.
Das ist die übliche Ursache, wenn Diagramme zweier Skripte auf einer Seite unterschiedlich
breit und gegeneinander versetzt stehen.

Abhilfe: jedem diagrammzeichnenden Skript denselben ausdrücklichen Aufruf als erste Zeile
seines `WebPage()` geben:
```c
void WebPage() {
    WebChartSize(0, 260);   // Breite 0 = volle Containerbreite, unabhängig vom Slot
    ...
}
```

**HTML aus Dateien einbinden:**

Verwenden Sie `webSendFile("filename")`, um den Inhalt einer Datei vom Gerätedateisystem direkt an die Webseite zu senden. Dies ist nützlich für großes HTML, CSS oder JavaScript, das zu groß wäre, um in Bytecode-Konstanten kompiliert zu werden.

```c
void WebPage() {
    webSendFile("chart.html");  // Diagrammbibliothek von /chart.html einbinden
}
```

Die Datei wird in 256-Byte-Stücken gelesen und per `WSContentSend` gesendet. Der Dateiname kann mit oder ohne führendes `/` angegeben werden.

### Benutzerdefinierte Web-Handler

Benutzerdefinierte HTTP-Endpunkte auf dem Tasmota-Webserver registrieren. Wenn eine Anfrage eintrifft, wird der `WebOn()`-Callback aufgerufen, wobei die Handler-Nummer über `webHandler()` zugänglich ist.

| Funktion | Beschreibung |
|----------|-------------|
| `webOn(int num, "url")` | Handler 1–10 für den angegebenen URL-Pfad registrieren (10 Endpunkte insgesamt über alle Slots, 7 vor dem 23.12.2026) |
| `webOn(int num, "url", 1)` | Dasselbe, aber die Seite verlangt das Web-Passwort (ABI 37, siehe unten) |
| `int webHandler()` | Gibt die Handler-Nummer (1–10) innerhalb des `WebOn()`-Callbacks zurück |
| `int webArg("name", buf)` | HTTP-Anfrageparameter in char-Puffer lesen, gibt Länge zurück (0 wenn fehlend) |

Verwenden Sie `webSend(buf)`, um den Antwortkörper auszugeben. Der Standard-Inhaltstyp der Antwort ist `text/plain`.

**Beispiel — JSON-API-Endpunkt:**
```c
char buf[128];

void WebOn() {
    int h = webHandler();
    if (h == 1) {
        // GET /v1/json?id=xxx
        char id[32];
        int len = webArg("id", id);
        sprintf(buf, "{\"handler\":1,\"id\":\"%s\",\"value\":42}", id);
        webSend(buf);
    }
}

int main() {
    webOn(1, "/v1/json");
    return 0;
}
```

**Beispiel — Mehrere Endpunkte:**
```c
void WebOn() {
    int h = webHandler();
    char buf[64];
    if (h == 1) {
        sprintf(buf, "{\"temp\":%.1f}", smlGet(1));
        webSend(buf);
    }
    if (h == 2) {
        webSend("OK");
    }
}

int main() {
    webOn(1, "/api/sensor");
    webOn(2, "/api/ping");
    return 0;
}
```

**Hinweise:**
- Bis zu 10 Handler können registriert werden (1–10), über alle Slots zusammen
- URLs müssen mit `/` beginnen (z.B. `/v1/json`, `/api/data`)
- `webOn()` wird in `main()` aufgerufen — Handler werden beim Programmstart registriert
- Auf dem ESP32 antwortet jede `webOn`-Seite auch auf **Port 82** (`http://<ip>:82/v1/json`, seit 23.12.2026). Programme, die regelmäßig abfragen, nehmen besser Port 82, dann bleibt Port 80 für den Browser frei
- Der `WebOn()`-Callback läuft nachdem `main()` zurückgekehrt ist (wie andere Callbacks)
- `webArg()` liest sowohl GET-Abfrageparameter als auch POST-Formularfelder
- Äquivalent zu Scripter's `won(N, "/url")` + `>onN`-Abschnitt
- CORS ist aktiviert, sodass Endpunkte von externen Anwendungen zugänglich sind (nicht bei Seiten mit Web-Passwort)

**Seiten mit Web-Passwort** *(ABI 37)*: `webOn(3, "/einstellungen", 1)` schützt eine Seite wie die eigenen Seiten von Tasmota. Ohne Anmeldung bekommt der Browser 401, und `WebOn()` läuft nicht. Eine solche Seite wird ohne CORS-Kopfzeile gesendet, eine Seite von einer anderen Adresse (Port 80 und 82 zählen als verschieden) kann sie also nicht lesen. Ist auf dem Gerät kein Web-Passwort gesetzt, ist die Seite offen wie die übrige Weboberfläche. Wie bei `/cm` muss der Aufruf außerdem von einer Seite des Geräts kommen (Referer-Prüfung, an außer bei `SetOption128 1`): Links und `fetch()` aus eigenen Seiten gehen, eine von Hand eingetippte Adresse oder ein Lesezeichen wird ohne Antwort abgewiesen. Deshalb die Seite selbst offen lassen und den Endpunkt schützen, über den sie ihre Daten liest und speichert. Gedacht für Einstellungen und Zugangsdaten; Seiten, die andere Geräte abfragen (EcoTracker, EVCC), bleiben besser offen.

### UDP-Multicast (Scripter-kompatibel)

Float-Variablen zwischen Tasmota-Geräten über UDP-Multicast auf 239.255.255.250:1999 teilen.
Kompatibel mit Tasmota Scripter's globalem Variablenprotokoll.

| Funktion | Beschreibung |
|----------|-------------|
| `float udpRecv("name")` | Letzten empfangenen Wert für benannte Variable abrufen (0 wenn keiner) |
| `int udpReady("name")` | Gibt 1 zurück wenn neuer Wert seit letzter Prüfung empfangen |
| `void udpSendArray("name", float_arr, count)` | Float-Array per binären Multicast senden |
| `int udpRecvArray("name", float_arr, maxcount)` | Float-Array empfangen, gibt tatsächliche Anzahl zurück |
| `udpSendStr("name", char str[])` | String über UDP-Multicast senden |

**Protokoll:**
- Einzelner Float: sende `=>name:[4 Bytes IEEE-754 Float]`
- Float-Array: sende `=>name:[2-Byte LE Anzahl][N x 4-Byte Float]`
- Empfang: sowohl ASCII (`=>name=value`) als auch binär (einzeln oder Array)
- Multicast-Gruppe: `239.255.255.250`, Port `1999`
- Maximal 8 überwachte Variablennamen, je 16 Zeichen
- Maximal 64 Floats pro Array

**Callback:** Definieren Sie `void UdpCall()`, um bei jeder empfangenen Variable benachrichtigt zu werden.
Der UDP-Socket wird beim ersten Schreibzugriff auf eine globale Variable, `udpRecv()`- oder `udpReady()`-Aufruf automatisch initialisiert.
Skalare `global` Float-Variablen werden bei Zuweisung automatisch per UDP gesendet (kein expliziter Aufruf nötig).

**Socket-Watchdog:** Der Multicast-Socket hat einen eingebauten Inaktivitäts-Watchdog (Standard: 60 Sekunden). Wenn innerhalb der Timeout-Periode kein Paket empfangen wird, wird der Socket automatisch geschlossen und neu geöffnet. Dies behebt das bekannte ESP32-Problem, bei dem der UDP-Empfangspfad nach variabler Zeit stillschweigend aufhört zu funktionieren. Mit `udp(8, 0, sekunden)` kann der Timeout geändert werden (0 = deaktiviert).

**Beispiel (Skalar — automatischer Broadcast):**
```c
global float temperature = 0.0;  // als 'global' deklariert → sendet automatisch bei Zuweisung

void EverySecond() {
    temperature = 20.0 + sin(counter) * 5.0;
    // Kein udpSend() noetig — Zuweisung an 'global' Variable sendet automatisch
}

void UdpCall() {
    float remote = udpRecv("temperature");
    // Fernwert verarbeiten...
}
```

**Beispiel (Array):**
```c
float sensors[8];

void EverySecond() {
    // 8 Sensorwerte als Array senden
    udpSendArray("sensors", sensors, 8);
}

void UdpCall() {
    float remote[8];
    int n = udpRecvArray("sensors", remote, 8);
    // n = Anzahl der tatsaechlich empfangenen Floats
}
```

### Allgemeine UDP-Funktion

Scripter-kompatible `udp()`-Funktion für beliebige UDP-Kommunikation. Verwendet einen separaten Socket von der Multicast-Variablenfreigabe oben.

| Funktion | Beschreibung |
|----------|-------------|
| `int udp(0, int port)` | UDP-Port öffnen. Gibt 1 bei Erfolg zurück |
| `int udp(1, char buf[])` | Empfangenen String in buf lesen. Gibt Byteanzahl zurück (0 = nichts) |
| `void udp(2, char str[])` | Antwort an Absender-IP und -Port senden |
| `void udp(3, char url[], char str[])` | String an url mit dem Port von `udp(0)` senden |
| `int udp(4, char buf[])` | Remote-Absender-IP als String. Gibt Länge zurück |
| `int udp(5)` | Remote-Absender-Port zurückgeben |
| `int udp(6, char url[], int port, char str[])` | String an beliebige url:port senden |
| `int udp(7, char url[], int port, int arr[], int count)` | Array als Rohbytes an url:port senden |
| `int udp(8, int welcher, int sekunden)` | Socket-Inaktivitäts-Timeout setzen (welcher: 0=Multicast, 1=Allgemeiner Port; 0=deaktiviert) |
| `int udp(9, char mcast_ip[], int port)` | Beliebiger UDP-Multicast-Gruppe beitreten und an Port binden. Gibt 1 bei Erfolg zurück |

**Hinweise:**
- Das erste Argument (Modus) muss ein ganzzahliges Literal (0-9) sein
- Modi 6 und 7 erstellen einen temporären Socket (kein vorheriges `udp(0)` nötig)
- Modus 1 ist nicht-blockierend: gibt sofort 0 zurück wenn kein Paket verfügbar
- Modus 7 sendet das untere Byte jedes Array-Elements
- Modus 8 konfiguriert den Socket-Watchdog: wenn innerhalb von `sekunden` kein Paket empfangen wird, wird der Socket automatisch zurückgesetzt. Standard ist 60 Sekunden. 0 zum Deaktivieren.
- Modus 9 tritt einer benutzerdefinierten Multicast-Gruppe bei (z.B. SMA Speedwire `239.12.255.254:9522`). Empfang über `udp(1, buf)`. Ersetzt eine bestehende Unicast-Bindung auf demselben Socket; `udp(0, port)` erneut aufrufen, um zurück zu Unicast zu wechseln.
- Modus 9 auf die bereits offene Gruppe baut den Socket neu auf und meldet die Mitgliedschaft erneut, ohne die Gruppe zu verlassen (ab 1.6.92): Andere Zuhörer im Netz werden nicht gestört. Ältere Firmware meldet sich dabei jedes Mal ab.

### I2C-Bus

Direkter I2C-Bus-Zugriff für Sensortreiber (erfordert `USE_I2C`). Alle Funktionen nehmen `bus` als letzten Parameter (0 oder 1).

| Funktion | Beschreibung |
|----------|-------------|
| `int i2cExists(int addr, int bus)` | Prüfen ob Gerät an Adresse antwortet. Gibt 1 zurück wenn gefunden |
| `int i2cRead8(int addr, int reg, int bus)` | Einzelnes Byte aus Register lesen. Gibt Bytewert (0–255) zurück |
| `int i2cWrite8(int addr, int reg, int val, int bus)` | Einzelnes Byte in Register schreiben. Gibt 1=ok, 0=Fehler zurück |
| `int i2cRead(int addr, int reg, char buf[], int len, int bus)` | `len` Bytes in char-Array lesen. Gibt 1=ok zurück |
| `int i2cWrite(int addr, int reg, char buf[], int len, int bus)` | `len` Bytes aus char-Array schreiben. Gibt 1=ok zurück |
| `int i2cRead0(int addr, char buf[], int len, int bus)` | `len` Bytes ohne Register lesen. Gibt 1=ok zurück |
| `int i2cWrite0(int addr, int reg, int bus)` | Nur Register-Byte schreiben (keine Daten). Gibt 1=ok zurück |
| `int i2cSetDevice(int addr, int bus)` | Prüfen ob Adresse **nicht belegt** und ansprechbar. Gibt 1=verfügbar zurück |
| `i2cSetActiveFound(int addr, "type", int bus)` | Adresse als belegt registrieren. Loggt Erkennung |
| `int i2cReadRS(int addr, int reg, char buf[], int len, int bus)` | I2C-Lesen mit Repeated-Start (SMBus) |
| `I2cResetActive(int addr, int bus)` | Beanspruchte I2C-Adresse freigeben |

**Hinweise:**
- `bus` = 0 oder 1 — wählt welcher I2C-Bus verwendet wird
- Adresse ist 7-Bit (0x00–0x7F), z.B. `0x48` für TMP102
- Register ist 8-Bit (0x00–0xFF)
- Pufferfunktionen verwenden `char[]`-Arrays — jedes Element enthält ein Byte (0–255)
- Maximale Pufferlänge ist 255 Bytes
- Gibt 0 zurück wenn I2C nicht einkompiliert ist oder die Operation fehlschlägt
- `i2cSetDevice` + `i2cSetActiveFound` verwenden, um I2C-Adressen korrekt zu beanspruchen und Konflikte mit Tasmota-Treibern zu vermeiden

**Beispiel — TMP102-Temperatursensor auf Bus 0 lesen:**
```c
#define TMP102_ADDR  0x48
#define TMP102_TEMP  0x00
#define I2C_BUS      0

void EverySecond() {
    if (!i2cExists(TMP102_ADDR, I2C_BUS)) return;

    char buf[2];
    if (i2cRead(TMP102_ADDR, TMP102_TEMP, buf, 2, I2C_BUS)) {
        // TMP102: 12-Bit Temperatur in oberen Bits von 2 Bytes
        int raw = (buf[0] << 4) | (buf[1] >> 4);
        if (raw > 2047) raw = raw - 4096;  // Vorzeichenerweiterung
        float temp = (float)raw * 0.0625;

        char out[64];
        sprintf(out, "TMP102: %.2f °C\n", temp);
        printString(out);
    }
}
```

### Smart Meter (SML)

Zählerstände auslesen und Zähler über Tasmota's SML-Treiber steuern (erfordert `USE_SML` oder `USE_SML_M`).

SML kann **ohne Scripter** laufen — nur `USE_UFILESYS` wird für dateibasierte Zählerbeschreibungen benötigt.
Der SML-Deskriptor-Tab der IDE verwaltet die Zählerdefinitionsdatei (`/sml_meter.def`) auf dem Gerät.

> **⚠ Stolperfalle: Rule1 teilt sich mit Scripter.** Der SML-Treiber gated
> auf `bitRead(rule_enabled, 0)` und läuft nur wenn **Rule1** aktiv ist
> (`tasm_rule = 1` aus TinyC, oder `Rule1 1` in der Konsole). Dasselbe Bit
> aktiviert auch jeden noch vorhandenen Scripter-`>S`-Abschnitt. Liegt ein
> altes `*.tas`-Skript noch im Flash (z.B. ein altes ottelo
> `1_SML_Chart.tas` / `2_SML_Chart_PV.tas`), wird es sofort wenn SML
> aktiviert wird seine eigenen Chart-HTML- und
> `setOnLoadCallback`-Registrierungen parallel zu deiner TinyC-`WebPage()`
> emittieren — Chart-Targets kollidieren, JS-Callbacks überschreiben sich
> gegenseitig, die Hauptseite zeigt halb-gezeichnete Charts.
>
> **Fix beim Portieren von Scripter:** Das Scripter-Quelltext via IDE-
> *Tools → Edit Script* löschen (Textfeld leeren, speichern). Der
> SML-Deskriptor in `/sml_meter.def` ist unabhängig und bleibt erhalten.

#### Zählerstände lesen

| Funktion | Beschreibung |
|----------|-------------|
| `float smlGet(int index)` | Zählerwert abrufen. Index 0 gibt Anzahl zurück, 1..N gibt Werte zurück |
| `int smlGetStr(int index, char buf[])` | Positiver Index: Zähler-ID/OBIS-Zeichenkette. Negativer Index: numerischer Wert mit voller Präzision als Zeichenkette (4 Nachkommastellen) — entspricht Scripter's `smls[-x]` |

**Hinweise:**
- Index ist 1-basiert: `smlGet(1)` gibt den ersten Zählerwert zurück
- `smlGet(0)` gibt die Gesamtzahl der Zählervariablen zurück
- Gibt 0 zurück wenn SML nicht einkompiliert ist oder der Index außerhalb des Bereichs liegt
- `smlGet()`-Werte entsprechen Scripter's `sml[x]`-Syntax (einfache Float-Präzision)
- `smlGetStr(-i, buf)` formatiert den zugrundeliegenden `double`-SML-Wert mit 4 Nachkommastellen — nützlich bei kumulativen Energiezählern, die `float`'s ~7-stellige Präzision überschreiten

**Beispiel:**
```c
void WebCall() {
    char buf[64];
    int n = smlGet(0);  // Gesamtzaehler
    int i = 1;
    while (i <= n) {
        float val = smlGet(i);
        sprintf(buf, "{s}Meter %d{m}%.2f{e}", val);
        webSend(buf);
        i++;
    }
}
```

#### Zähler-Setup

Einen Zähler-Deskriptor laden und die seriellen Pins zur Laufzeit binden
(statt über das GPIO-Template), sodass ein einziges Firmware-Image jeden
Zähler bedient — nur die Datei `/sml_meter.def` wird getauscht.

| Funktion | Beschreibung |
|----------|-------------|
| `int smlScripterLoad(char path[])` | SML-Zähler-Deskriptor aus einer Datei laden (z. B. `"/sml_meter.def"`). Liefert 1 bei Erfolg. |
| `int smlApplyPins(char path[], int rxPin, int txPin, int flags)` | Deskriptor laden **und** den Zähler an `rxPin`/`txPin` starten. `flags`-Bit 4 (`16`) wählt den invertierten/IR-Lesekopf-Eingang. Liefert 1 bei Erfolg. Einmal aus `main()` aufrufen. |

#### Erweiterte Zählersteuerung

Diese Funktionen erfordern, dass `USE_SML_SCRIPT_CMD` in der Firmware aktiviert ist.

| Funktion | Beschreibung |
|----------|-------------|
| `int smlWrite(int meter, char buf[])` | Hex-Sequenz an Zähler senden (z.B. Aufweck- oder Anfragebefehle) |
| `int smlWrite(int meter, "hex")` | Dasselbe, mit Zeichenketten-Literal (kein temporärer Puffer nötig) |
| `int smlRead(int meter, char buf[])` | Rohen Zählerpuffer in char-Array lesen, gibt gelesene Bytes zurück |
| `int smlSetBaud(int meter, int baud)` | Baudrate des seriellen Ports eines Zählers ändern |
| `int smlSetWStr(int meter, char buf[])` | Asynchrone Schreibzeichenkette für nächsten geplanten Sendevorgang setzen |
| `int smlSetWStr(int meter, "hex")` | Dasselbe, mit Zeichenketten-Literal |
| `int smlSetOptions(int options)` | Globale SML-Optionen-Bitmaske setzen |
| `int smlGetV(int sel)` | Daten-Gültigkeitsflags abrufen/zurücksetzen (0=abrufen, 1=zurücksetzen) |

**Hinweise:**
- `meter` ist der 1-basierte Zählerindex aus dem SML-Deskriptor
- `smlWrite` und `smlSetWStr` akzeptieren entweder ein `char[]`-Array oder ein Zeichenketten-Literal — der Compiler erkennt automatisch welche Variante verwendet wird
- `smlWrite` sendet eine hex-kodierte Bytesequenz (z.B. `"AA0100"`) an den seriellen Port des Zählers
- `smlRead` kopiert den rohen Empfangspuffer in ein char-Array für benutzerdefiniertes Parsen
- `smlSetBaud` ändert dynamisch die Baudrate des Zählers (nützlich für Zähler, die Geschwindigkeitsverhandlung erfordern)
- `smlSetWStr` setzt eine Hex-Zeichenkette, die beim nächsten geplanten Zählerabfragezyklus gesendet wird
- Diese Funktionen ersetzen Scripter's `>F`/`>S`-Abschnitt-Zählersteuerungsbefehle

**Beispiel — OBIS-Zähler-Aufwecksequenz:**
```c
void EverySecond() {
    // Zeichenketten-Literal — kein temporaerer Puffer noetig
    smlWrite(1, "2F3F210D0A");  // "/?!\r\n" in Hex
}
```

**Beispiel — Dynamische Baudratenverhandlung:**
```c
void EverySecond() {
    // Zaehlerantwort lesen
    char buf[64];
    int n = smlRead(1, buf);
    if (n > 0 && buf[0] == 0x06) {
        // ACK empfangen, auf hohe Geschwindigkeit umschalten
        smlSetBaud(1, 9600);
    }
}
```

#### SML-Deskriptor-Editor (IDE)

Die IDE enthält einen **SML-Deskriptor**-Tab im linken Bereich zur Verwaltung von Zählerdefinitionen:

- **Zähler-Datenbank**: Ein Dropdown lädt `.tas`-Zählerdefinitionen aus der [Community-Datenbank](https://github.com/ottelo9/tasmota-sml-script)
- **Benutzerdefinierte Zähler-URL**: Die Datenbank-URL wird aus `/sml_meter_url.txt` auf dem Gerätedateisystem gelesen. Um ein anderes Zähler-Repository zu verwenden, bearbeiten Sie diese Datei mit einer URL, die auf ein Verzeichnis mit einer `smartmeter.json`-Indexdatei zeigt. Die Standard-URL verweist auf das Community-GitHub-Repository.
- **RX/TX-Pin-Auswahl**: Dropdowns werden aus den freien GPIOs des Geräts befüllt (über `freegpio`-API)
- **Pin-Platzhalter**: `%0rxpin%` und `%0txpin%` in Deskriptoren werden beim Speichern durch die ausgewählten Pins ersetzt
- **Auf Gerät speichern**: Extrahiert nur den `>M`-Abschnitt und speichert ihn als `/sml_meter.def`
- **Von Gerät laden**: Liest die aktuelle `/sml_meter.def` vom Gerät

#### Callback-Zusammenführung

Viele `.tas`-Zählerdateien erfordern periodischen Code (Scripter's `>S`- und `>F`-Abschnitte) für Zählerkommunikation, Aufwecksequenzen oder Baudratenverhandlung. In TinyC schreiben Sie diese direkt als Callback-Funktionen im SML-Editor:

```
void EverySecond() {
    smlWrite(1, "2F3F210D0A");
}

>M 1
+1,3,s,16,9600,SML,1
1,1-0:1.8.0*255(@1,Energy In,kWh,E_in,3
#
```

**Funktionsweise:**
1. Schreiben Sie TinyC-Callback-Funktionen (`EverySecond()`, `Every100ms()` usw.) an beliebiger Stelle im SML-Editor — vor oder nach dem `>M`-Abschnitt
2. Beim **Speichern** geht nur der `>M`-Abschnitt als `/sml_meter.def` auf das Gerät
3. Beim **Kompilieren** führt die IDE automatisch SML-Callbacks in das Hauptprogramm zusammen:
   - Wenn der Haupteditor bereits denselben Callback hat — wird der SML-Code an den bestehenden Funktionsrumpf angefügt
   - Wenn der Haupteditor ihn nicht hat — wird eine neue Callback-Funktion erstellt
4. Der zusammengeführte Quellcode wird als ein Programm kompiliert — SML-Code und Hauptcode teilen sich dieselben Globalen und Funktionen

### SPI-Bus

Direkter SPI-Bus-Zugriff für Sensoren und Displays. Unterstützt sowohl Hardware-SPI (unter Verwendung der von Tasmota konfigurierten Pins) als auch Software-Bitbang auf beliebigen GPIO-Pins.

| Funktion | Beschreibung |
|----------|-------------|
| `int spiInit(int sclk, int mosi, int miso, int speed_mhz)` | SPI-Bus initialisieren. Gibt 1=ok zurück |
| `spiSetCS(int index, int pin)` | Chip-Select-Pin für Slot-Index (1–4) setzen |
| `int spiTransfer(int cs, char buf[], int len, int mode)` | Bytes übertragen. Gibt übertragene Bytes zurück |

**`spiInit`-Pin-Modi:**
- `sclk = -1` — Tasmota's primären Hardware-SPI-Bus verwenden (GPIO in Tasmota konfiguriert)
- `sclk = -2` — HSPI sekundären Hardware-SPI-Bus verwenden (nur ESP32)
- `sclk >= 0` — Bitbang-Modus mit GPIO-Pins (`sclk`, `mosi`, `miso`)
- Setzen Sie `mosi` oder `miso` auf -1, wenn nicht benötigt (z.B. Nur-Lesen- oder Nur-Schreiben-Gerät)
- `speed_mhz` setzt die Taktfrequenz für Hardware-SPI (wird für Bitbang ignoriert)

**`spiTransfer`-Modi:**
| Modus | Beschreibung |
|-------|-------------|
| 1 | 8-Bit pro Element — jedes `buf[]`-Element = 1 übertragenes Byte |
| 2 | 16-Bit pro Element — jedes `buf[]`-Element = 2 Bytes (MSB zuerst) |
| 3 | 24-Bit pro Element — jedes `buf[]`-Element = 3 Bytes (MSB zuerst) |
| 4 | 8-Bit mit CS-Umschaltung pro Byte — CS geht für jedes Byte Low/High |

**Hinweise:**
- Der `cs`-Parameter ist ein 1-basierter CS-Slot-Index (entsprechend `spiSetCS`). Verwenden Sie 0 für keine automatische CS-Verwaltung
- Die Übertragung ist Vollduplex: `buf[]` wird geschrieben (MOSI) und gelesene Werte (MISO) ersetzen jedes Element
- Die maximale praktische Übertragungslänge ist durch Ihre char-Array-Größe begrenzt
- SPI-Ressourcen werden automatisch bereinigt, wenn die VM stoppt
- Hardware-SPI erfordert in Tasmota konfigurierte SPI-Pins (Template- oder Modul-Einstellungen)

**Beispiel — MAX31855-Thermoelement lesen (SPI, 32-Bit-Lesung):**
```c
#define CS_PIN  5

int main() {
    spiInit(-1, -1, -1, 4);   // HW-SPI bei 4 MHz
    spiSetCS(1, CS_PIN);       // CS-Slot 1 = Pin 5

    char buf[4];
    buf[0] = 0; buf[1] = 0; buf[2] = 0; buf[3] = 0;
    spiTransfer(1, buf, 4, 1); // 4 Bytes lesen

    // MAX31855: Bits 31..18 = 14-Bit Thermoelement-Temperatur
    int raw = ((buf[0] << 8) | buf[1]) >> 2;
    if (raw & 0x2000) raw = raw - 16384;  // Vorzeichenerweiterung
    float temp = (float)raw * 0.25;

    char out[64];
    sprintf(out, "Thermocouple: %.2f °C\n", temp);
    printString(out);
    return 0;
}
```

### TWAI / CAN-Bus (ESP32)

Der ESP32 hat einen eingebauten TWAI-Controller (Two-Wire Automotive
Interface, elektrisch identisch zu CAN 2.0). Die meisten ESP32-S3 /
ESP32-C3 / ESP32-C6 Boards können ihn über beliebige zwei GPIOs
via GPIO-Matrix exponieren. Ein 3.3 V CAN-Transceiver (SN65HVD230,
TCAN332, TJA1051 mit Level-Shifter, ...) ist zwingend zwischen MCU
und dem Differential-Bus-Paar (CAN_H / CAN_L) erforderlich.

| Funktion | Beschreibung |
|----------|-------------|
| `int twaiBegin(int rx_pin, int tx_pin, int kbits, int mode)` | TWAI-Treiber installieren + starten. `kbits` aus {10, 25, 50, 100, 125, 250, 500, 800, 1000}. `mode`: 0=NORMAL (ACK auf Bus), 1=NO_ACK (Self-Test mit Loopback-Jumper für Software-Validierung ohne Transceiver). Returns 0=ok, -1=err |
| `twaiEnd()` | Treiber stoppen, Pins freigeben. Vor jedem erneuten `twaiBegin()` notwendig (Treiber ist Single-Instance) |
| `int twaiAvailable()` | Anzahl RX-Frames in der Treiber-Queue. 0 wenn leer |
| `int twaiRecv(int meta[], char data[], int max_dlc)` | Einen RX-Frame abholen. `meta[0]=ID, meta[1]=ext_flag, meta[2]=dlc`. `data[0..dlc-1]` mit Payload gefüllt. Returns Anzahl Payload-Bytes (0 = Queue leer, <0 = Treiber-Fehler) |
| `int twaiSend(int id, char data[], int dlc, int ext_flag)` | Einen Frame senden. Returns 0=ok, -1=err. `ext_flag=0` Standard-11-Bit-ID, `=1` Extended-29-Bit |
| `int twaiStatus(int counters[])` | Snapshot des Treiber-Zustands. Fuellt `counters[]` mit `[state, tx_err, rx_err, tx_failed, rx_missed, arb_lost, bus_err]`. Returns Status: 0=gestoppt, 1=läuft, 2=bus-off, 3=recovering |
| `int twaiFilter(int id_acc, int id_mask, int ext_flag)` | Acceptance-Filter setzen. `id_acc` matcht `RX_ID & ~id_mask`; `id_mask=0` akzeptiert nur die exakte ID, `id_mask=0x1FFFFFFF` akzeptiert alles. Muss VOR `twaiBegin()` aufgerufen werden. Returns 0=ok |

**Hinweise:**
- Mode 1 (NO_ACK) dient nur dem Software-Bring-up — der Controller treibt TX, erwartet aber keinen ACK. Mit TX→RX-Jumper am selben MCU lässt sich der Protokoll-Stack ohne Transceiver validieren.
- Nach Bus-Off (Status 2) `twaiEnd()` + `twaiBegin()` aufrufen zum Reset.
- **ESP32-C3 GPIO 9** ist ein BOOT-Strap-Pin mit Pull-up. Funktioniert als TWAI-TX, aber **NICHT** als TWAI-RX (Strap hält die Leitung dominant). RX auf einen Non-Strap-Pin legen (10, 18, 19, ...).

**Beispiel — Sniffer der jeden Frame loggt:**
```c
int rx_meta[4];
char rx_data[8];
int rx_total = 0;

void EveryLoop() {
    while (twaiAvailable() > 0) {
        int n = twaiRecv(rx_meta, rx_data, 8);
        if (n <= 0) break;
        rx_total = rx_total + 1;
        char ext = rx_meta[1] ? 'E' : 'S';
        addLog("CAN RX #%d %cID=0x%X DLC=%d  %02X %02X %02X %02X %02X %02X %02X %02X",
            rx_total, ext, rx_meta[0], rx_meta[2],
            rx_data[0], rx_data[1], rx_data[2], rx_data[3],
            rx_data[4], rx_data[5], rx_data[6], rx_data[7]);
    }
}

int main() {
    twaiBegin(38, 39, 250, 0);   // rx=38, tx=39, 250 kbit/s, NORMAL
    addLog("CAN-Sniffer bereit");
    return 0;
}
```

Vollständige SLCAN-über-TCP-Bridge: `examples/slcan_bridge_tcp.tc`.

### Display-Zeichnung

Erfordert einen Tasmota-Build mit aktiviertem `USE_DISPLAY` und einem konfigurierten Display-Treiber. Alle Zeichenfunktionen arbeiten direkt auf dem Tasmota-Display-Renderer — viel effizienter als das Erstellen von DisplayText-Befehlszeichenketten.

#### Einrichtung & Steuerung

| Funktion | Beschreibung |
|----------|-------------|
| `dspClear()` | Display löschen, Position auf (0,0) zurücksetzen |
| `dspPos(x, y)` | Aktuelle Zeichenposition setzen (Pixel) |
| `dspFont(f)` | Schriftart setzen (0-7), setzt Textgröße auf 1 für Nicht-GFX-Schriften zurück |
| `dspSize(s)` | Textgrößen-Multiplikator setzen |
| `dspColor(fg, bg)` | Vordergrund- und Hintergrundfarbe setzen (16-Bit RGB565) |
| `dspPad(n)` | Text-Auffüllung für `dspDraw()` setzen: positiv = linksbündig aufgefüllt auf n Zeichen, negativ = rechtsbündig aufgefüllt auf n Zeichen, 0 = aus |
| `dspDim(val)` | Display-Helligkeit setzen (0-15) |
| `dspOnOff(on)` | Display ein- (1) oder ausschalten (0) |
| `dspUpdate()` | Display-Aktualisierung erzwingen (erforderlich für E-Paper-Displays) |
| `dspWidth()` | Gibt Display-Breite in Pixeln zurück |
| `dspHeight()` | Gibt Display-Höhe in Pixeln zurück |

#### Zeichenprimitiven

Alle Primitiven verwenden die aktuelle Position, die durch `dspPos()` gesetzt wurde, und die aktuelle Vordergrundfarbe, die durch `dspColor()` gesetzt wurde.

| Funktion | Beschreibung |
|----------|-------------|
| `dspDraw(buf)` | Textzeichenkette an aktueller Position zeichnen |
| `dspPixel(x, y)` | Einzelnen Pixel an (x,y) zeichnen |
| `dspLine(x1, y1)` | Linie von aktueller Position zu (x1,y1) zeichnen, aktualisiert Position |
| `dspHLine(w)` | Horizontale Linie von aktueller Position, Breite w, aktualisiert Position |
| `dspVLine(h)` | Vertikale Linie von aktueller Position, Höhe h, aktualisiert Position |
| `dspRect(w, h)` | Rechteckumriss an aktueller Position zeichnen |
| `dspFillRect(w, h)` | Gefülltes Rechteck an aktueller Position zeichnen |
| `dspCircle(r)` | Kreisumriss an aktueller Position mit Radius r zeichnen |
| `dspFillCircle(r)` | Gefüllten Kreis an aktueller Position zeichnen |
| `dspRoundRect(w, h, r)` | Abgerundetes Rechteck an aktueller Position mit Eckenradius r |
| `dspFillRoundRect(w, h, r)` | Gefülltes abgerundetes Rechteck |
| `dspTriangle(x1, y1, x2, y2)` | Dreieck von aktueller Position zu (x1,y1) und (x2,y2) |
| `dspFillTriangle(x1, y1, x2, y2)` | Gefülltes Dreieck |

#### Bild & Rohbefehle

| Funktion | Beschreibung |
|----------|-------------|
| `dspPicture("file.jpg", scale)` | Bilddatei vom Dateisystem an aktueller Position zeichnen (scale: 0=Original) |
| `int dspLoadImage("file.jpg")` | JPG in PSRAM als RGB565-Pixelspeicher laden, gibt Slot 0-3 zurück (-1 bei Fehler). Bleibt im Speicher bis VM stoppt. Nur ESP32+JPEG_PICTS |
| `dspPushImageRect(slot, sx, sy, dx, dy, w, h)` | Teilrechteck aus geladenem Bild auf Bildschirm zeichnen. Liest aus Bild bei (sx,sy), schreibt auf Bildschirm bei (dx,dy), Größe w×h. Für Hintergrund-Wiederherstellung (z.B. Uhrzeiger über Zifferblatt) |
| `int imgCreate(w, h)` | Eine **leere** RGB565-Leinwand (w×h Pixel, 2 Byte/Pixel) im PSRAM anlegen und ihre Bild-Slot-Nummer liefern (0-3, -1 bei Speichermangel / keinem freien Slot). Der Slot verhält sich wie ein per JPG geladener Slot für `dspPushImageRect`/`dspImageWidth`/`dspImageHeight`/`dspImgText[Burn]`, unterstützt zusätzlich aber `imgBeginDraw()`. Höchstens 1024×1024. Wird bei `TinyCStop` automatisch freigegeben |
| `imgBeginDraw(slot)` | **Alle `dsp*`-Zeichenprimitive umleiten** (dspLine, dspFillCircle, dspText, dspRect, dspPixel, dspTriangle, …) — sie schreiben dann in den Pixelspeicher der Leinwand statt auf das physische Display. Muss mit `imgEndDraw()` abgeschlossen werden. Verschachtelte Aufrufe werden ignoriert (Phase 1 = jeweils nur eine Umleitung). Der Slot muss mit `imgCreate` angelegt worden sein (per JPG geladene Slots werden abgelehnt) |
| `imgEndDraw()` | Das physische Display wieder als Ziel der `dsp*`-Primitive einsetzen. Ohne Wirkung, wenn keine Umleitung aktiv ist |
| `imgClear(slot, color)` | Die ganze Leinwand schnell mit einer RGB565-Farbe füllen. Entspricht `imgBeginDraw(slot); dspColor(color,color); dspFillRect(...); imgEndDraw();`, ist aber deutlich schneller (memset-basiert). Markiert die gesamte Leinwand als verändert |
| `imgBlit(dst, src, sx, sy, dx, dy, w, h)` | Ein Rechteck **von einer Leinwand in eine andere** kopieren (oder innerhalb derselben — memmove-sicher). Quellrechteck (sx,sy,w,h) → Zielrechteck bei (dx,dy). Beide Seiten werden beschnitten, Argumente außerhalb der Grenzen sind also harmlos. Der veränderte Bereich des Ziels wird automatisch mit dem berührten Rechteck vereinigt. Typischer Einsatz: eine saubere Referenzleinwand neben einer Arbeitsleinwand halten und mit `imgBlit(work, clean, x, y, x, y, w, h)` einen kleinen Bereich vor dem Neuzeichnen wiederherstellen |
| `imgInvalidate(slot, x, y, w, h)` | Ein Rechteck von Hand in den veränderten Bereich des Slots aufnehmen — nützlich nach direkten Änderungen am Puffer oder um das Übertragen eines Bereichs zu erzwingen, den `markDirty` nicht erfasst hat |
| `imgFlush(slot, panel_x, panel_y)` | Nur den **veränderten Bereich** einer Leinwand auf das Panel bei (panel_x+dx, panel_y+dy) übertragen und den Bereich anschließend zurücksetzen. Primitive in die Leinwand zeichnen und am Ende eines Bildes `imgFlush` aufrufen — kein manuelles Rechnen mit umschließenden Rechtecken nötig. Darf **nicht** aufgerufen werden, solange eine `imgBeginDraw`-Umleitung aktiv ist. Ohne Wirkung, wenn nichts verändert wurde |
| `int dspImageWidth(slot)` | Breite des geladenen Bildes im Slot abfragen (0 bei ungültigem Slot) |
| `int dspImageHeight(slot)` | Höhe des geladenen Bildes im Slot abfragen (0 bei ungültigem Slot) |
| `int dspTextWidth(len)` | Pixelbreite für `len` Zeichen im aktuellen Font und Textgröße. Für transparenten Text auf Bildhintergrund: Text messen, zeichnen, später Hintergrund mit `dspPushImageRect` wiederherstellen |
| `int dspTextHeight()` | Pixelhöhe für aktuellen Font und Textgröße |
| `dspImgText(slot, x, y, color, fieldWidth, align, text)` | Text auf ein Bild-Teilrechteck im RAM zusammensetzen und das Ergebnis in einer einzigen SPI-Transaktion übertragen (flimmerfrei). Der Bildpuffer liefert die Hintergrundpixel; nur Vordergrund-Fontpixel werden überschrieben. `slot`: Bild-Slot von `dspLoadImage()`. `x, y`: Pixelposition auf dem Bild (und Bildschirm). `color`: RGB565-Textfarbe. `fieldWidth`: Gesamtfeldbreite in Zeichen — wenn größer als Textlänge, zeigt der Rest den Bildhintergrund; 0 für automatisch (passt genau zum Text). `align`: 0=links, 1=rechts, 2=zentriert (Ausrichtung innerhalb des Feldes). `text`: der darzustellende String. Funktioniert mit EPD-Fonts 1-4 (gesetzt via `dspText("[f1]")`..`dspText("[f4]")`) bei jeder Textgröße. Beispiel: `dspText("[f2s1]"); dspImgText(img, 10, 10, 0, 28, 0, buf);` |
| `int dspLoadImageFromCam(cam_slot)` | JPEG aus einem PSRAM **Cam-Slot** (1-4, gefüllt über `camControl(10, ...)`) in einen freien RGB565 **Bild-Slot** (0-3) dekodieren. Gibt den neuen Bild-Slot zurück, -1 bei Fehler. Der Quell-Cam-Slot bleibt unverändert. Nur ESP32+JPEG_PICTS+Kamera |
| `void dspFreeImage(img_slot)` | Einen RGB565-**Bild-Slot** (0-3) freigeben, der zuvor mit `dspLoadImage` / `dspLoadImageFromCam` geladen wurde. In einer Per-Frame-Kameraschleife unverzichtbar, damit die 4 Bild-Slots nicht ausgehen: dekodieren → anzeigen/`lvglCanvasSetImgSlot` → den Slot des Vorframes freigeben. |
| `dspImgTextBurn(slot, x, y, color, fieldWidth, align, text)` | Glyphen-Pixel direkt **in** den Bildpuffer schreiben — im Gegensatz zu `dspImgText` wird das Display NICHT angefasst. Für kopflose Cam-Boards (kein TFT angeschlossen), um Zeitstempel/Label in ein Frame zu brennen, bevor es neu kodiert wird. Fällt auf Font12 Größe 1 zurück, wenn kein Renderer aktiv ist; bei vorhandenem Display werden aktueller Font und Größe respektiert (`dspText("[f2s1]")` etc.). Parameter identisch zu `dspImgText` |
| `int dspImageToCam(img_slot, cam_slot, quality)` | RGB565-Bild-Slot zurück in einen Cam-Slot als JPEG kodieren (über esp32-camera `fmt2jpg`). `quality` 1..63 (esp_camera-Konvention, niedriger=besser; 12 ≈ JPEG Q=85). Gibt kodierte Byte-Größe zurück, -1 bei Fehler. Das Ergebnis ist sofort einsatzbereit für `camControl(11, cam_slot, fh)` (Datei speichern), Mail-Anhang oder jeden anderen Cam-Slot-Konsument |
| `dspText(buf)` | Rohen DisplayText-Befehl ausführen (z.B. `"[z][x50][y20]Hello"`) |

#### Vordefinierte Farbkonstanten (RGB565)

Die folgenden Farbkonstanten sind **vordefiniert** — kein `#define` nötig:

| Konstante | Wert | Konstante | Wert |
|-----------|------|-----------|------|
| `BLACK` | 0 | `WHITE` | 65535 |
| `RED` | 63488 | `GREEN` | 2016 |
| `BLUE` | 31 | `YELLOW` | 65504 |
| `CYAN` | 2047 | `MAGENTA` | 63519 |
| `ORANGE` | 64800 | `PURPLE` | 30735 |
| `GREY` | 33808 | `DARKGREY` | 21130 |
| `LIGHTGREY` | 50712 | `DARKGREEN` | 992 |
| `NAVY` | 16 | `MAROON` | 32768 |
| `OLIVE` | 33792 | | |

Benutzerdefinierte `#define`-Überschreibungen haben Vorrang vor vordefinierten Farben.

#### Beispiel

```c
int counter;
char buf[32];

void EverySecond() {
    counter++;

    dspClear();
    dspColor(WHITE, BLACK);    // Weiss auf Schwarz

    // Titel
    dspFont(2);
    dspSize(2);
    dspPos(10, 10);
    dspDraw("TinyC Display");

    // Zaehler
    dspFont(1);
    dspSize(1);
    sprintf(buf, "Count: %d", counter);
    dspPos(10, 60);
    dspDraw(buf);

    // Roten Rahmen um den Zaehler zeichnen
    dspColor(RED, BLACK);
    dspPos(5, 55);
    dspRect(150, 25);

    // Blauen gefuellten Kreis zeichnen
    dspColor(BLUE, BLACK);
    dspPos(200, 80);
    dspFillCircle(20);

    dspUpdate();  // noetig fuer E-Paper
}

int main() {
    counter = 0;
    dspClear();
    return 0;
}
```

### Touch-Buttons & Slider

GFX-Touch-Buttons und Slider auf dem Display erstellen. Diese Komfortfunktionen formatieren intern `[b...]` und `[bs...]` DisplayText-Befehle.

#### Button-Erstellung

| Funktion | Beschreibung |
|----------|-------------|
| `dspButton(num, x, y, w, h, oc, fc, tc, ts, "text")` | Power-Button erstellen (steuert Relais `num`) |
| `dspTButton(num, x, y, w, h, oc, fc, tc, ts, "text")` | Virtuellen Toggle-Button erstellen (MQTT TBT) |
| `dspPButton(num, x, y, w, h, oc, fc, tc, ts, "text")` | Virtuellen Push-Button erstellen (MQTT PBT) |
| `dspSlider(num, x, y, w, h, nelem, bg, fc, bc)` | Slider erstellen |

Parameter: `num` = Button-Index (0-15), `x,y` = Position, `w,h` = Größe, `oc` = Umrissfarbe, `fc` = Fuellfarbe, `tc` = Textfarbe, `ts` = Textgröße, `nelem` = Slider-Segmente, `bg` = Hintergrundfarbe, `bc` = Balkenfarbe.

#### Zustand setzen & lesen

| Funktion | Beschreibung |
|----------|-------------|
| `dspButtonState(num, val)` | Button-Zustand setzen (0/1) oder Slider-Wert (0-100) |
| `int touchButton(num)` | Button-Zustand lesen: 0/1 für Buttons, -1 wenn undefiniert |
| `int touchGet(sel)` | Rohzustand des Touch-Panels, ausgewählt über `sel`: `0` = gedrückt (0/1), `1` = x-Koordinate, `2` = y-Koordinate, `-1`/`-2` = unkalibriertes rohes x/y. Für Gesten oder frei geformte Berührflächen, wo die Abstraktion aus `touchButton` / Touch-Slider nicht passt. |
| `dspButtonDel(num)` | Button/Slider `num` löschen, oder alle wenn `num` = -1 |

#### Touch-Callback

Der `TouchButton`-Callback wird bei Touch-Ereignissen mit Button-Index und Wert aufgerufen:

```c
void TouchButton(int btn, int val) {
    if (btn == 0) {
        // Toggle-Button gedrueckt, val = 0 oder 1
        char buf[16];
        sprintf(buf, "%d", val);
        tasmCmd("Power1", buf);
    }
    if (btn == 1) {
        // Slider bewegt, val = 0-100
        char buf[16];
        sprintf(buf, "%d", val);
        tasmCmd("Dimmer", buf);
    }
}

int main() {
    dspTButton(0, 10, 10, 100, 50, WHITE, BLUE, WHITE, 2, "Light");
    dspSlider(1, 10, 80, 200, 40, 10, DARKGREY, WHITE, CYAN);
    return 0;
}
```

### TinyUI — Retained-Mode-Widget-Schicht

Eine dünne Retained-Mode-UI-Schicht auf den primitiven `dsp*`-Aufrufen. Bietet:

* **Bildschirme** — bis zu 256 logische Screens; Umschalten löscht die Zeichenfläche, entfernt interaktive Widgets und zeichnet passive Widgets des neuen Screens neu.
* **Theme** — eine einzige globale Farb-/Padding-Palette, die auf alle Widgets angewendet wird.
* **Passive Widgets** (`uiLabel`, `uiProgress`, `uiGauge`) — in einem separaten Pool (`tc_ui_widgets[TC_UI_MAX_WIDGETS]`, 16 Einträge per Default). Sie überdauern `uiScreen()`-Wechsel und werden automatisch neu gezeichnet.
* **Interaktive Widgets** (`uiCheckbox`, `uiIcon`) — auf dem bestehenden VButton-Pool (`MAX_TOUCH_BUTTONS` Einträge). Ereignisse laufen über den normalen `TouchButton(num, state)`-Callback. **Eigener Indexraum, getrennt von passiven Widgets.**

TinyUI ist wirklich klein: ~400 Zeilen C, kein zusätzlicher RAM im unbenutzten Zustand, keine zusätzlichen Abhängigkeiten, und verwendet den bestehenden Display-Renderer. Im Vergleich zu LVGL (~150–500 KB Flash, 10–30 KB RAM).

#### API

| Funktion | Beschreibung |
|---|---|
| `uiScreen(int id)` | Zu Screen `id` (0..255) wechseln. Fuellt Canvas mit `theme.bg`, löscht alle VButtons, zeichnet passive Widgets des neuen Screens neu. Danach eigene `build_screenN()` aufrufen, um interaktive Widgets wiederherzustellen. |
| `uiTheme(bg, accent, text, border)` | Globale Palette setzen (RGB565). Wird von danach erstellten Widgets verwendet. |
| `uiClearScreen()` | Canvas mit `theme.bg` füllen. |
| `uiLabel(num, x, y, w, h, "text", align)` | Passives Textlabel im Widget-Pool-Slot `num` (0..15). `align`: `-1`=rechts, `0`=zentriert, `1`=links. |
| `uiLabelSet(num, "text")` oder `uiLabelSet(num, buf)` | Label-Text aktualisieren und neu zeichnen. Akzeptiert Stringliteral oder `char[]`-Puffer. |
| `uiProgress(num, x, y, w, h, value, max)` | Horizontaler Fortschrittsbalken. Bereich `0..max`. |
| `uiProgressSet(num, value)` | Balkenwert aktualisieren + neu zeichnen. |
| `uiGauge(num, x, y, r, value, vmin, vmax)` | 240°-Skala zentriert bei `x,y`, Radius `r`. Erneuter Aufruf mit gleichem `num` bewegt die Nadel. |
| `uiCheckbox(num, x, y, w, h, "label")` | Interaktive rastende Toggle-Checkbox über VButton-Slot `num`, Trefferfläche vom Aufrufer bestimmt (`w` × `h`, Minimum 8×8). Ein `TouchButton(num, state)` pro Tap, `state` = neuer rastender Wert (0/1). |
| `uiButton(num, x, y, w, h, "label")` | Tastender Momentantaster im VButton-Slot `num` (gleiche Trefferflächen-Regel wie `uiCheckbox`). Feuert `TouchButton(num, 1)` beim Drücken und `TouchButton(num, 0)` beim Loslassen — für Auslöseaktionen (Puls, Klingel, Weiter). |
| `uiIcon(num, x, y, img_slot)` | *(reserviert)* bildbasiertes Icon — Verdrahtung zum Image-Slot-System folgt. |

Passive Widgets (Label/Progress/Gauge) verwenden einen Indexraum (0..15). Checkboxes / Pushbuttons / Icons teilen sich den VButton-Indexraum (0..MAX_TOUCH_BUTTONS-1). Die beiden Indexräume kollidieren **nicht** miteinander.

#### Beispiel

```c
int current = 1;
float power = 0;

void build_screen1() {
    uiLabel(0,   0,  0, 320, 30, "Dashboard",   0);
    uiLabel(1,  10, 50, 150, 20, "Power:  0 W", 1);
    uiProgress(3, 10, 80, 300, 18, 0, 1000);
}

void main() {
    uiTheme(0x0000, 0x07FF, 0xFFFF, 0x39E7);  // bg, accent, text, border
    uiScreen(1);
    build_screen1();
}

void EverySecond() {
    power = power + 50; if (power > 1000) power = 0;
    char buf[32];
    sprintfFloat(buf, "Power: %.0f W", power);
    uiLabelSet(1, buf);
    uiProgressSet(3, power);
}
```

Siehe `examples/tinyui_demo.tc` für ein 3-Screen-Demo mit Live-Werten, Arc-Gauge und interaktiven Checkboxes.

#### Compile-time-Limits

| Konstante | Default | Zweck |
|---|---|---|
| `TC_UI_MAX_WIDGETS` | 16 | Passiver Widget-Pool (`tc_ui_widgets[]`) |
| `MAX_TOUCH_BUTTONS` | 16 | Interaktiver VButton-Pool (geteilt mit `dspButton/dspTButton/…`) |

### Audio

| Funktion | Beschreibung |
|---|---|
| `audioVol(int vol)` | Audiolautstärke setzen (0-100) |
| `audioPlay("file.mp3")` | MP3-Datei vom Dateisystem abspielen |
| `audioSay("hello")` | Text-zu-Sprache-Ausgabe |
| `audioMicGain(int gain)` | Mikrofon-Eingangsverstärkung (1-100) für den Codec-ADC (ES7210/ES8311) des Audio-Plugins setzen — das Eingangs-Pendant zu `audioVol`. Läuft über das Audio-BinPlugin, also der Weg, die Mic-Verstärkung auf Boards zu setzen, wo das Plugin den Codec besitzt (z. B. P4). |

Erfordert einen auf dem Gerät konfigurierten I2S-Audiotreiber.

**Plugin-Mikrofon (Boards mit geteiltem Codec, z. B. P4).** Wo das Audio-Plugin den Codec besitzt
(der Vollduplex-ES8311 + ES7210 des P4), kann der native `i2sMic*`-Pfad weiter unten keinen zweiten
I2S-Kanal öffnen. Stattdessen die Verstärkung mit `audioMicGain(gain)` setzen und die Live-Lautheit
über `pluginQuery(buf, 42, 0, 10)` lesen — Audio-Plugin **Modul 42, Selektor 10 = Mic-Pegel** (siehe
`examples/mic_plugin_level.tc`). Hinweis: gleichzeitiges Abspielen **und** Mic wird auf diesem
Vollduplex-Codec noch nicht unterstützt — es ist ein Pegel-/Listen-Pfad.

```c
audioVol(50);              // Lautstaerke auf 50% setzen
audioPlay("/alarm.mp3");   // MP3-Datei abspielen
audioSay("sensor alert");  // Text sprechen
```

#### Rohe I2S-Ausgabe

Zugriff auf niedrigerer Ebene auf einen I2S-DAC/-Verstärker, um eigene
PCM-Samples zu streamen (z. B. eine WAV-Datei stückweise abzuspielen).

| Funktion | Beschreibung |
|----------|-------------|
| `int i2sBegin(int mclk, int bclk, int lrclk, int dout, int sampleRate)` | I2S-TX-Pins und Abtastrate (Hz) konfigurieren. `mclk=-1` für einen reinen I2S-Verstärker (MAX98357A/PCM5102); ein Codec-DAC (ES8311/WM8960) braucht den MCLK-Pin (256·fs) **und** seine per I2C aus dem Skript gesetzten Register. Gibt 0 bei Erfolg, -1 bei Fehler zurück. |
| `int i2sWrite(int[] pcm, int frames)` | `frames` 16-Bit-Stereo-PCM-Samples aus `pcm` an den I2S-Bus schreiben (blockiert bis eingereiht). Liefert geschriebene Frames. |
| `i2sStop()` | I2S-Treiber und Pins freigeben. |
| `int fileReadPCM16(int handle, int[] pcm, int frames, int wavChannels)` | Liest bis zu `frames` 16-Bit-Samples aus einer offenen WAV-Datei in `pcm` (Stereo→Mono-Mischung wenn `wavChannels == 2`). Gibt gelesene Frames zurück (0 bei EOF). Passt zu `i2sWrite()`. |
| `int i2sMicBegin(int mclk, int bclk, int lrclk, int din, int sampleRate)` | Öffnet einen I2S-RX-(Mikrofon-)Kanal als Master. `mclk=-1` für ein reines MEMS-/PDM-Mikro; ein Codec-ADC (ES7210) braucht MCLK (256·fs) + per I2C gesetzte Register. Gibt 0 bei Erfolg, -1 bei Fehler zurück. |
| `int i2sMicRead(int[] buf, int max)` | Liest bis zu `max` 16-Bit-Mono-Samples vom Mikrofon in `buf`. Gibt die gelesene Anzahl zurück. |
| `int i2sMicLevel()` | RMS-Lautstärke 0..32767 über einen ~256-Sample-Block — ein günstiger Pegelmesser, kein Puffer nötig. |
| `void i2sMicStop()` | Stoppt den Mikrofon-RX-Kanal und gibt ihn frei. |
| `int i2sDuplexBegin(int mclk, int bclk, int ws, int dout, int din, int sampleRate)` | Öffnet EIN Vollduplex-I2S-Kanalpaar (TX+RX, gemeinsamer Takt). Nötig für einen kombinierten Codec (z. B. WM8960), dessen ADC vom I2S-TX getaktet wird — ein separater `i2sMicBegin`-RX-Kanal bekommt keinen Takt und bleibt stumm. Danach spielt `i2sWrite()` auf dem TX ab und `i2sMicLevel()`/`i2sMicRead()` lesen das Mikrofon **gleichzeitig**. Stop mit `i2sStop()` + `i2sMicStop()`. Gibt 0 bei Erfolg, -1 bei Fehler zurück. |

### Persistente Variablen

| Funktion | Beschreibung |
|---|---|
| `saveVars()` | Alle `persist` Globals in die `.pvs`-Datei des Programms speichern |

Persist-Variablen werden automatisch beim Programmstart geladen und beim `TinyCStop` gespeichert. Verwenden Sie `saveVars()` um an kritischen Stellen zu speichern (z.B. nach Mitternachts-Zähleraktualisierung).

### Watch-Variablen (Änderungserkennung)

| Funktion | Beschreibung |
|---|---|
| `changed(var)` | Gibt 1 zurück wenn Watch-Variable vom Schattenwert abweicht |
| `delta(var)` | Gibt aktuell - Schatten zurück (int oder float je nach Variablentyp) |
| `written(var)` | Gibt 1 zurück wenn Variable seit letztem `snapshot()` zugewiesen wurde |
| `snapshot(var)` | Schattenwert aktualisieren und Written-Flag löschen |

Watch-Variablen sind Compiler-Intrinsics — sie erzeugen Inline-Vergleichscode ohne Laufzeit-Overhead (kein Syscall).

### Deep Sleep (ESP32)

| Funktion | Beschreibung |
|---|---|
| `deepSleep(int sekunden)` | Tiefschlaf mit Timer-Aufwachen nach `sekunden` |
| `deepSleepGpio(int sekunden, int pin, int level)` | Tiefschlaf mit Timer + GPIO-Aufwachen (0=low, 1=high) |
| `int wakeupCause()` | Gibt ESP32-Aufwachgrund zurück (0=Reset, 2=EXT0, 3=EXT1, 4=Timer, ...) |

Persistente Variablen und Einstellungen werden vor dem Tiefschlaf automatisch gespeichert.

```c
// Alle 5 Minuten aufwachen zum Sensor-Ablesen
int cause = wakeupCause();
if (cause == 4) {
    // Timer-Aufwachen — Sensor lesen, Daten senden
}
deepSleep(300);  // 300 Sekunden schlafen

// Schlafen bis GPIO12 HIGH wird (oder max 1 Stunde)
deepSleepGpio(3600, 12, 1);
```

### Hardware-Register

Direkt auf Peripherie-Register des ESP32 zugreifen (für Low-Level-Treiber und Debugging).

| Funktion | Beschreibung |
|----------|-------------|
| `int peekReg(int addr)` | 32-Bit-Wert aus Peripherie-Register lesen |
| `pokeReg(int addr, int val)` | 32-Bit-Wert in Peripherie-Register schreiben |

### Email (ESP32 — benötigt USE_SENDMAIL)

| Funktion | Beschreibung |
|---|---|
| `mailBody(body)` | E-Mail-Text setzen (HTML). `body` ist ein `char[]`-Array |
| `mailAttach("/pfad")` | Dateianhang vom Dateisystem hinzufügen (String-Literal, bis zu 8) |
| `int mailSend(params)` | E-Mail senden. `params` ist `char[]` mit `[server:port:user:passwd:von:an:betreff]`. Gibt 0=ok zurück |

Für einfache E-Mails ohne Anhänge den Text nach `]` in params setzen:
```c
char cmd[200];
strcpy(cmd, "[smtp.gmail.com:465:user:pass:von@x.com:an@y.com:Alarm] Sensor ausgeloest!");
int result = mailSend(cmd);
```

Für E-Mails mit Dateianhängen `mailBody()` und `mailAttach()` vor `mailSend()` verwenden:
```c
// Text aufbauen
char body[200];
sprintf(body, "<h1>Tagesbericht</h1><p>Temperatur: %d C</p>", "%.1f");

// Text und Anhaenge registrieren
mailBody(body);
mailAttach("/daten.csv");
mailAttach("/log.txt");

// Senden — params nur [server:port:user:passwd:von:an:betreff]
char params[200];
strcpy(params, "[*:*:*:*:*:an@example.com:Tagesbericht]");
int result = mailSend(params);
// result: 0=ok, 1=Parse-Fehler, 4=Speicherfehler
```

`*` für Server/Port/User/Passwort/Von-Felder verwenden um `#define`-Standardwerte aus `user_config_override.h` zu nutzen.

### Tesla Powerwall (ESP32 — benötigt TESLA_POWERWALL)

Zugriff auf die lokale Tesla Powerwall API über HTTPS. Verwendet die SSL-Implementierung der E-Mail-Bibliothek (Standard-Arduino-SSL funktioniert nicht mit Powerwall).

**Benötigt:** `#define TESLA_POWERWALL` in `user_config_override.h` und die ESP-Mail-Client-Bibliothek.

| Funktion | Beschreibung |
|----------|-------------|
| `int pwlRequest(url)` | Konfigurationsbefehl oder API-Anfrage. Gibt 0=ok, -1=Fehler zurück |
| `pwlBind(&var, pfad)` | Globale Float-Variable für Auto-Fill registrieren. Pfad mit `#`-Trenner (max 24 Bindings) |
| `float pwlGet(pfad)` | Float-Wert aus letzter Antwort. Unterstützt `[N]`-Suffix für N-tes Vorkommen |
| `int pwlStr(pfad, buf)` | String aus letzter Antwort in `char[]`-Puffer extrahieren. Gibt Länge zurück |

**Empfohlener Ansatz — `pwlBind` (einmal parsen, alle füllen):**

Globale Variablen mit JSON-Pfaden in `Setup()` registrieren. Wenn `pwlRequest()` eine Antwort erhält, wird JSON **einmal** geparst und alle passenden gebundenen Variablen direkt gefüllt. Keine String-Ersetzungen, kein wiederholtes Parsen.

```c
float sip, sop, bip, hip, pwl, rper;

void Setup() {
    pwlRequest("@D192.168.188.60,email@example.com,meinpasswort");
    pwlRequest("@C0x000004714B006CCD,0x000004714B007969");

    // Bindings registrieren — originale JSON-Schluesselnamen verwenden
    pwlBind(&sip, "site#instant_power");
    pwlBind(&sop, "solar#instant_power");
    pwlBind(&bip, "battery#instant_power");
    pwlBind(&hip, "load#instant_power");
    pwlBind(&pwl, "percentage");
    pwlBind(&rper, "backup_reserve_percent");
}

void Loop() {
    // Alle passenden Bindings werden automatisch gefuellt:
    pwlRequest("/api/meters/aggregates");
    // sip, sop, bip, hip sind jetzt gesetzt

    pwlRequest("/api/system_status/soe");
    // pwl ist jetzt gesetzt

    pwlRequest("/api/operation");
    // rper ist jetzt gesetzt
}
```

**Konfigurations-Präfixe:**
| Präfix | Beschreibung |
|---------|-------------|
| `@Dip,email,passwort` | IP und Zugangsdaten konfigurieren |
| `@Ccts1,cts2` | CTS-Seriennummern konfigurieren (werden in Antworten maskiert) |
| `@N` | Auth-Cookie löschen (erneute Authentifizierung erzwingen) |

**Häufige API-Endpunkte:**
| Endpunkt | Daten |
|----------|-------|
| `/api/meters/aggregates` | Netz-, Batterie-, Haus-, Solarleistung (W) |
| `/api/system_status/soe` | Ladestand / Batterieprozent |
| `/api/system_status` | Systemstatus-Informationen |
| `/api/operation` | Betriebsmodus, Reserveprozent |
| `/api/meters/readings` | Detaillierte Zählerablesung pro CTS |

**N-tes Vorkommen:** `pwlGet("key[N]")` extrahiert das N-te Vorkommen eines wiederholten Schlüssels aus der JSON-Antwort. Nützlich für `/api/meters/readings` mit mehreren CTS-Objekten mit gleichen Schlüsselnamen:

```c
// Netzphasen — CTS2 Grid-Phasen sind Vorkommen 6,7,8 von "p_W"
phs1 = pwlGet("p_W[6]");
phs2 = pwlGet("p_W[7]");
phs3 = pwlGet("p_W[8]");
```

**Ad-hoc-Zugriff:** `pwlGet()` und `pwlStr()` stehen für einmalige Wertextraktion zur Verfügung, aber `pwlBind()` wird für wiederholtes Polling bevorzugt, da es erneutes Parsen vermeidet.

### Adressierbare LED-Streifen (WS2812 — benötigt USE_WS2812)

WS2812 / NeoPixel adressierbare LED-Streifen direkt aus TinyC steuern.

**Benötigt:** `#define USE_WS2812` in `user_config_override.h`.

| Funktion | Beschreibung |
|----------|-------------|
| `setPixels(array, len, offset)` | Setzt `len` Pixel aus `array`, ab Strip-Position `offset & 0x7FF`. Aktualisiert den Strip sofort. |
| `int rgbLed(gpio, color)` | Steuert eine **einzelne** WS2812/NeoPixel an `gpio` mit gepacktem `0xRRGGBB`-`color` (`0` schaltet sie aus). Liefert 1 bei Erfolg, 0 bei Fehler. Der RMT-Treiber wird beim ersten Aufruf für diesen Pin angelegt. Praktisch für eine On-Board-Status-LED (z. B. GPIO8 auf einem ESP32-C6-Devboard) und vom Matter-Farblicht-Beispiel zum Darstellen von Hue/Saturation/Level genutzt. |

**Farbformat:** Jedes Array-Element (und `rgbLed`s `color`) ist `0xRRGGBB` (24-Bit RGB als Integer gepackt).

**RGBW-Modus:** Bit 12 von offset setzen (`offset | 0x1000`) für RGBW-Modus. Im RGBW-Modus kodieren zwei aufeinanderfolgende Array-Elemente ein Pixel (High-Word = `0x00RG`, Low-Word = `0xBW00`).

**Beispiel — Regenbogen-Effekt:**
```c
int leds[60];

void setup() {
    for (int i = 0; i < 60; i++) {
        int hue = (i * 256) / 60;
        leds[i] = hueToRGB(hue);
    }
    setPixels(leds, 60, 0);
}

int hueToRGB(int h) {
    int r, g, b;
    int region = h / 43;
    int remainder = (h - region * 43) * 6;
    switch (region) {
        case 0:  r = 255; g = remainder; b = 0; break;
        case 1:  r = 255 - remainder; g = 255; b = 0; break;
        case 2:  r = 0; g = 255; b = remainder; break;
        case 3:  r = 0; g = 255 - remainder; b = 255; break;
        case 4:  r = remainder; g = 0; b = 255; break;
        default: r = 255; g = 0; b = 255 - remainder; break;
    }
    return (r << 16) | (g << 8) | b;
}
```

---

### ESP Kamera (ESP32)

Kamera-Unterstützung für ESP32-Boards mit OV2640/OV3660/OV5640-Sensoren. Zwei Modi verfügbar:

- **Tasmota Webcam-Treiber** (sel 0-7): Verwendet den Standard `USE_WEBCAM` Treiber. `USE_WEBCAM` in `user_config_override.h` definieren.
- **TinyC integrierte Kamera** (sel 8-18): Direkter esp_camera-Treiber mit boardspezifischen Pins, MJPEG-Streaming auf Port 81 und PSRAM-Slot-Verwaltung. `USE_TINYC_CAMERA` definieren (via `-DTINYC_CAMERA` Build-Flag). Keine `USE_WEBCAM` Abhängigkeit.

Beide Modi unterstützen `mailAttachPic()` für E-Mail-Bildanhänge (bis zu 4 Bilder pro E-Mail).

#### Kamera-Init mit eigenen Pins (TinyC integrierter Modus)

```c
// Pin-Reihenfolge: pwdn, reset, xclk, sda, scl, d7..d0, vsync, href, pclk
int campins[] = {-1, -1, 15, 4, 5, 16, 17, 18, 12, 10, 8, 9, 11, 6, 7, 13};
int ok = cameraInit(campins, PIXFORMAT_JPEG, FRAMESIZE_VGA, 12, 0, 0, -1);
```

| Funktion | Beschreibung |
|----------|-------------|
| `cameraInit(pins[], format, framesize, quality, fb_count, grab_mode, xclk_freq)` | Kamera mit Pin-Array initialisieren. Gibt 0=ok, sonst Fehler zurück. `fb_count`=0 auto, `grab_mode`=0 auto, `xclk_freq`=-1 Standard 20MHz. |

#### Kamerasteuerung (camControl)

Alle Kamera-Operationen nutzen `camControl(sel, p1, p2)`:

**Tasmota Webcam-Treiber (sel 0-7, benötigt USE_WEBCAM):**

| sel | Funktion | Beschreibung |
|-----|----------|-------------|
| 0 | `camControl(0, resolution, 0)` | Init über Tasmota-Treiber (WcSetup) |
| 1 | `camControl(1, bufnum, 0)` | Bild in Tasmota Pic-Buffer aufnehmen (1-4) |
| 2 | `camControl(2, option, wert)` | Optionen setzen (WcSetOptions) |
| 3 | `camControl(3, 0, 0)` | Breite abfragen |
| 4 | `camControl(4, 0, 0)` | Höhe abfragen |
| 5 | `camControl(5, on_off, 0)` | Tasmota Stream-Server starten/stoppen |
| 6 | `camControl(6, param, 0)` | Bewegungserkennung (-1=Bewegung lesen, -2=Helligkeit lesen, ms=Intervall) |

**TinyC integrierte Kamera (sel 7-18, benötigt USE_WEBCAM oder USE_TINYC_CAMERA):**

| sel | Funktion | Beschreibung |
|-----|----------|-------------|
| 7 | `camControl(7, bufnum, dateiHandle)` | Bild-Buffer in Datei speichern, gibt Bytes zurück |
| 8 | `camControl(8, 0, 0)` | Sensor-PID abfragen (z.B. 0x2642 = OV2640, 0x3660 = OV3660) |
| 9 | `camControl(9, param, wert)` | Sensor-Parameter setzen (siehe Tabelle) |
| 10 | `camControl(10, slot, 0)` | Bild in PSRAM-Slot aufnehmen (1-4), gibt JPEG-Größe zurück |
| 11 | `camControl(11, slot, dateiHandle)` | PSRAM-Slot in Datei speichern, gibt Bytes zurück |
| 12 | `camControl(12, slot, 0)` | PSRAM-Slot freigeben (0 = alle Slots) |
| 13 | `camControl(13, 0, 0)` | Kamera deinitialisieren + alle Slots + Stream stoppen |
| 14 | `camControl(14, slot, 0)` | Slot-Größe in Bytes abfragen (0 wenn leer) |
| 15 | `camControl(15, on_off, 0)` | MJPEG Stream-Server auf Port 81 starten/stoppen |
| 16 | `camControl(16, intervall_ms, schwelle)` | Bewegungserkennung aktivieren (0=deaktivieren) |
| 17 | `camControl(17, sel, 0)` | Bewegungswert: 0=Trigger, 1=Helligkeit, 2=ausgelöst, 3=Intervall |
| 18 | `camControl(18, 0, 0)` | Bewegungs-Referenzbuffer freigeben |
| 19 | `camControl(19, addr, mask)` | Rohes Sensorregister lesen |
| 20 | `camControl(20, addr, val)` | Rohes Sensorregister schreiben |
| 21 | `camControl(21, score_x100, 0)` | **Personenerkennung** auf dem Bild in Kameraplatz 1 — gibt die Zahl der Treffer zurück, `<0` bei Fehler. Braucht eine Firmware mit `-DUSE_TINYC_ESPDL` und das Modell als Datei; ohne beides liefert der Aufruf einfach −1 |
| 22 | `camControl(22, sel, 0)` | Ergebnis des letzten `camControl(21)` lesen: `0`=Anzahl, `1`=bester Score ×100, `2..5`=Kasten `x,y,w,h` (bereits auf die Originalgröße zurückgerechnet), `6`=Rechenzeit ms, `7`=JPEG-Entpacken ms |

#### Personenerkennung (ESP-DL)

Gebaut mit `-DUSE_TINYC_ESPDL` (nur ESP32-S3, **+759 kB Flash**). Das Modell ist
eine gewöhnliche **Datei** im Dateisystem, nicht Teil der Firmware — die OTA
bleibt klein, und ein Modellwechsel ist ein Datei-Upload. Gemessen an einer
DFRobot AI CAM DFR1154 (ESP32-S3, 240 MHz) am 16.09.2026:

| | |
|---|---|
| `pedestrian_detect_pico_s8_v1.espdl` (224×224) | 425 kB, Erkennung **216 ms** |
| Laden von der SD-Karte | 1,1 s, einmalig — das Modell bleibt geladen |
| JPEG eines 640×480-Bildes bei Skala 1/2 entpacken | **252 ms** |
| Speicherplan: PSRAM / intern | 2,29 MB / 76 kB |

⚠️ **Aus `TaskLoop()` aufrufen, niemals aus `EverySecond()`.** Ein Lauf dauert
~470 ms und läuft im aufrufenden Kontext; aus `EverySecond()` steht die
Hauptschleife so lange still. Das Muster ist: die billige Bewegungserkennung
(`camControl(16/17)`) ist der AUSLÖSER, das Netz die BESTÄTIGUNG.

```c
void EverySecond() {
    if (bewegung && !vorgemerkt) { vorgemerkt = 1; }   // hier nur vormerken
}
void TaskLoop() {
    if (vorgemerkt) {
        vorgemerkt = 0;
        int n = camControl(21, 50, 0);                 // Schwelle 0,50
        if (n > 0) {
            int score = camControl(22, 1, 0);
            int x = camControl(22, 2, 0);
            int y = camControl(22, 3, 0);
        }
    }
}
```

⚠️ **Verkleinert zu entpacken lohnt nicht so, wie man denkt.** `fmt2rgb888()`
kann nicht skalieren, `jpg2rgb565()` schon. Gemessen bei 640×480: voll
**305 ms**, 1/2 **252 ms**, 1/4 **225 ms**, 1/8 **43 ms**. Halbieren und
vierteln bringen kaum etwas, weil die Huffman-Dekodierung an der KOMPRIMIERTEN
Datenmenge hängt und sich nicht überspringen lässt — nur IDCT und Ausgabe
skalieren. Erst 1/8 trifft den DC-only-Schnellweg. Für einen Erkenner mit
224×224-Eingang ist 1/2 der richtige Schnitt (noch über 224, kein Verlust), für
einen Ganzbild-Bewegungswert dagegen 1/8 — und dort lohnt es sehr: Tasmotas
`LoadAvg` in der Hauptschleife fiel damit von 758 auf 66.

⚠️ `max_internal_size` an `dl::Model` ist **nicht sicher** und im Treiber auf 0
gedeckelt: ESP-DL prüft eine fehlgeschlagene Belegung nicht und greift auf null
zu (`LoadProhibited`, `EXCVADDR 00000000`). 64 kB lief zweimal mit 152 ms und
warf das Gerät beim dritten identischen Aufruf um.

Aufnahme (sel 10) kopiert das JPEG vom Kamera-Framebuffer in einen PSRAM-Slot und gibt den Framebuffer sofort zurück, was schnelle aufeinanderfolgende Aufnahmen ermöglicht. Bis zu 4 Slots können gleichzeitig Bilder halten.

**Wichtig:** Kamera-Aufnahme (`camControl(10, ...)`) muss in `TaskLoop()` (VM-Task-Thread) laufen. Aufruf aus `EverySecond()` (Haupt-Thread) friert das Gerät ein.

**Stream-Server (sel 15):** Startet einen MJPEG-Server auf Port 81 mit `/stream`, `/cam.mjpeg` und `/cam.jpg` Endpunkten. Wird automatisch verzögert, wenn WiFi noch nicht bereit ist (sicher für Autoexec). Der Stream wird auf der Tasmota-Hauptseite eingebettet.

#### Sensor-Parameter (sel=9)

| param | Einstellung | Bereich |
|-------|------------|---------|
| 0 | vflip | 0/1 |
| 1 | Helligkeit | -2..2 |
| 2 | Sättigung | -2..2 |
| 3 | hmirror | 0/1 |
| 4 | Kontrast | -2..2 |
| 5 | Bildgröße | FRAMESIZE_* |
| 6 | Qualität | 10..63 |
| 7 | Schärfe | -2..2 |
| 8 | Spezialeffekt | 0..6 |
| 9 | Weißabgleich automatisch | 0/1 |
| 12 | Belichtungsautomatik (AEC) | 0/1 |
| 13 | Nachtmodus (aec2, Register 0x3A00 Bit 2) | 0/1 — aus/an lässt die AEC neu einschwingen |
| 14 | Belichtungsziel (ae_level) | -5..5 |
| 15 | Belichtung von Hand (aec_value) | 0..max |
| 16 | Verstärkungsautomatik (AGC) | 0/1 |
| 17 | Verstärkung von Hand (agc_gain) | 0..64 |
| 18 | Verstärkungsgrenze (gainceiling) | ⚠️ OV3660: ROHWERT 0..0x3FF (0xF8 = 15,5x, 0x3FF = 64x), NICHT die Stufen 0..6 der gainceiling_t |
| 19 | Linsenkorrektur (lenc) | 0/1 |
| 20 | Gamma roh (raw_gma) | 0/1 |

Die Zeilen 8–20 fehlten bis 05.09.2026 in dieser Tabelle, obwohl die VM sie
längst ausführte (`xdrv_124_tinyc_vm.h`, `case 8` bis `case 20`).

Für längere Belichtung im Dunkeln reichen die Parameter nicht: die
Obergrenzen liegen in den Registern 0x3A02/03 (60 Hz) und 0x3A14/15 (50 Hz),
ab Werk 0x0930. Sie werden mit `camControl(20, adr, wert)` gesetzt; danach den
Nachtmodus (13) aus- und wieder einschalten, sonst bleibt eine laufende
Belichtung über einer neuen, niedrigeren Grenze stehen. Beispiel:
`webcam_tinyc.tc`, `nacht_anwenden()`.

#### E-Mail Bildanhänge

In PSRAM-Slots aufgenommene Bilder können per `mailAttachPic()` an E-Mails angehängt werden. Bis zu 4 Bilder pro E-Mail:

```c
// 2 Bilder in Slot 1 und 2 aufnehmen
camControl(10, 1, 0);
camControl(10, 2, 0);

// E-Mail mit beiden Bildern senden
mailBody("Bewegungsalarm");
mailAttachPic(1);
mailAttachPic(2);
mailSend("[*:*:*:*:*:user@example.com:Alarm]");
```

#### Aufnahme und Speichern Beispiel

```c
// Bild in PSRAM-Slot 1 aufnehmen
int size = camControl(10, 1, 0);

// Slot 1 in Datei speichern
int fh = fileOpen(path, 1);    // zum Schreiben oeffnen
int written = camControl(11, 1, fh);
fileClose(fh);

// MJPEG Stream auf Port 81 starten
camControl(15, 1, 0);
```

#### Zeitstempel- / Text-Overlay auf JPEG-Frames (Cam ↔ Bild Brücke)

Drei Hilfs-Syscalls verbinden **Cam-Slots** (JPEG im PSRAM, geschrieben von `camControl(10)`) und **Bild-Slots** (RGB565 im PSRAM, vom Display-Subsystem genutzt). Gemeinsam bilden sie eine Pipeline **Aufnahme → Dekodierung → Text-Overlay → Neu-Enkodierung → Speichern/Streamen** auf jedem Cam-Board, mit oder ohne physisch angeschlossenem Display.

| Funktion | Beschreibung |
|----------|-------------|
| `int dspLoadImageFromCam(cam_slot)` | JPEG aus Cam-Slot in einen freien RGB565-Bild-Slot dekodieren. Gibt Bild-Slot zurück, -1 bei Fehler. Quell-Cam-Slot bleibt unverändert |
| `dspImgTextBurn(slot, x, y, color, fieldw, align, text)` | Glyphen-Pixel direkt in den Bildpuffer schreiben (kein Display-Push). Parameter wie `dspImgText`. Funktioniert kopflos |
| `int dspImageToCam(img_slot, cam_slot, quality)` | Bild-Slot zurück in einen Cam-Slot als JPEG kodieren. Gibt Bytes zurück, -1 bei Fehler. `quality` 1..63 (12 ≈ Q=85) |

**Build-Voraussetzungen:** `USE_WEBCAM` oder `USE_TINYC_CAMERA`, zusätzlich `USE_DISPLAY` (für die Font-Tabellen — das TFT muss nicht verdrahtet sein), auf ESP32 mit `JPEG_PICTS` / PSRAM.

**Beispiel — Zeitstempel in VGA-Aufnahme brennen, auf Dateisystem speichern:**
```c
#define CAM_IN   1     // Cam-Slot mit der Rohaufnahme
#define CAM_OUT  2     // Cam-Slot der das gestempelte JPEG haelt
int  counter;
char path[40];
char line[48];

void main() {
    camControl(0, 8);  // Kamera init, FRAMESIZE_VGA (8 = VGA)
}

void TaskLoop() {
    if (camControl(10, CAM_IN, 0) <= 0) { return; }            // JPEG aufnehmen

    int img = dspLoadImageFromCam(CAM_IN);                      // → RGB565
    if (img < 0) { return; }

    sprintf(line, "%04d-%02d-%02d %02d:%02d:%02d",
            tasm_year, tasm_month, tasm_day,
            tasm_hour, tasm_minute, tasm_second);
    dspImgTextBurn(img, 10, 10, YELLOW, 0, 0, line);            // Overlay

    int jlen = dspImageToCam(img, CAM_OUT, 12);                 // Neu-Enkodierung
    if (jlen <= 0) { return; }

    counter = counter + 1;
    sprintf(path, "/snap_%04d.jpg", counter);
    int fh = fileOpen(path, 1);
    if (fh >= 0) {
        camControl(11, CAM_OUT, fh);                            // auf FS speichern
        fileClose(fh);
    }

    delay(60000);   // eine Aufnahme pro Minute
}
```

**Hinweise:**
- Aufnahme + Dekodierung + Neu-Enkodierung müssen in `TaskLoop()` (VM-Task-Thread) laufen. Aufruf aus `EverySecond()` friert das Gerät ein (gleiche Regel wie bei reinem `camControl(10)`).
- Font-Auswahl folgt dem Display-Stack: `dspText("[f2s1]")` vor `dspImgTextBurn` aufrufen, um einen größeren Font zu wählen. Auf kopflosen Boards ohne geladenen Display-Treiber fällt es auf Font12 Größe 1 zurück.
- Das Ergebnis in `CAM_OUT` verhält sich genau wie eine frische Aufnahme — es kann via `camControl(11)` in eine Datei geschrieben, via `mailAttachPic()` angehängt oder über den Stream-Server geroutet werden.

Siehe `snap_with_timestamp.tc` für die vollständige Pipeline oben.

#### Komplettes Kamera-Skript

Siehe `webcam_tinyc.tc` für ein vollständiges Sicherheitskamera-Beispiel mit MJPEG-Streaming, Bewegungserkennung, PIR-Alarm, E-Mail-Benachrichtigung, Zeitraffer und automatischem Aufräumen. Siehe `webcam.tc` für die Variante mit dem Tasmota Webcam-Treiber.

---

### HomeKit (ESP32 — benötigt USE_HOMEKIT)

Apple HomeKit-Integration — Geräte direkt aus TinyC als HomeKit-Zubehör bereitstellen. Sensoren, Lichter, Schalter und Steckdosen werden über Apple Home steuerbar. Alle HomeKit-gebundenen Variablen verwenden **native Float-Werte** — keine x10-Skalierung nötig.

**Benötigt:** `#define USE_HOMEKIT` in `user_config_override.h`.

#### Vordefinierte HomeKit-Konstanten

| Konstante | Wert | HAP-Kategorie | Variablen |
|-----------|------|---------------|-----------|
| `HK_TEMPERATURE` | 1 | Sensor (Temperatur) | 1: Temperatur in °C |
| `HK_HUMIDITY` | 2 | Sensor (Feuchte) | 1: Feuchte in % |
| `HK_LIGHT_SENSOR` | 3 | Sensor (Helligkeit) | 1: Lux-Wert |
| `HK_BATTERY` | 4 | Sensor (Batterie) | 3: Ladezustand, Schwach-Flag, Ladestatus |
| `HK_CONTACT` | 5 | Sensor (Kontakt) | 1: Offen/Geschlossen |
| `HK_SWITCH` | 6 | Schalter | 1: Ein/Aus |
| `HK_OUTLET` | 7 | Steckdose | 1: Ein/Aus |
| `HK_LIGHT` | 8 | Licht (Farbe) | 4: Power, Hue, Saturation, Brightness |

#### HomeKit-Funktionen

| Funktion | Beschreibung |
|----------|-------------|
| `hkSetCode(code)` | Kopplungscode festlegen (Format: `"XXX-XX-XXX"`) |
| `hkAdd(name, typ)` | Gerät hinzufügen — Name und Typ (z.B. `HK_TEMPERATURE`) |
| `hkVar(variable)` | Float-Variable an das aktuelle Gerät binden |
| `int hkReady(variable)` | Gibt 1 zurück wenn HomeKit diese Variable geändert hat (löscht Flag automatisch) |
| `int hkStart()` | Deskriptor fertigstellen und HomeKit starten. Gibt 0=ok zurück |
| `int hkInit(char descriptor[])` | HomeKit mit Raw-Deskriptor starten |
| `hkReset()` | Alle Kopplungsdaten löschen (Werksreset). Nach Neustart erneut koppeln |
| `hkStop()` | HomeKit-Server beenden |

#### hkReady() — Änderungsabfrage

`hkReady(var)` funktioniert wie `udpReady()` — gibt 1 zurück wenn Apple Home diese Variable seit dem letzten Aufruf geändert hat, und löscht das Flag automatisch. Die Firmware schreibt den Wert direkt in die globale Variable, daher ist keine manuelle Zuweisung nötig. Da `global` Variablen automatisch per UDP senden, ist kein expliziter Aufruf mehr nötig:

```c
void EverySecond() {
    // global Variablen senden automatisch bei Zuweisung — kein expliziter udpSend noetig
}
```

#### HomeKitWrite-Callback (Optional)

Wird aufgerufen wenn Apple Home einen Wert ändert. Der Wert ist bereits in der globalen Variable gespeichert bevor dieser Callback läuft — nur für lokale Seiteneffekte wie Relais-Weiterleitung verwenden:

```c
void HomeKitWrite(int dev, int var, float val) {
    // dev = Geraeteindex (Reihenfolge der hkAdd-Aufrufe, ab 0)
    // var = Variablenindex (Reihenfolge der hkVar-Aufrufe pro Geraet, ab 0)
    // val = neuer Float-Wert von Apple Home (bereits in der Variablen gespeichert)
    // Nur fuer Seiteneffekte wie tasm_power = 1 noetig
}
```

#### Builder-Pattern (hkAdd + hkVar)

Geräte werden schrittweise definiert. `hkAdd()` beginnt ein Gerät, `hkVar()` bindet Float-Variablen daran. Mehrere `hkVar()`-Aufrufe für Geräte mit mehreren Eigenschaften (z.B. Licht mit Farbe):

```c
// Farbiges Licht — 4 Variablen: Power, Hue, Saturation, Brightness
float pwr, hue, sat, bri;

hkSetCode("111-22-333");
hkAdd("Lampe", HK_LIGHT);
hkVar(pwr); hkVar(hue); hkVar(sat); hkVar(bri);

// Einfacher Sensor — 1 Variable
float temp;
hkAdd("Temperatur", HK_TEMPERATURE);
hkVar(temp);

hkStart();
```

#### Vollständiges Beispiel — Büro mit Licht + Sensoren

```c
// HomeKit-gebundene Variablen (native Float-Werte)
float mh_pwr, mh_hue, mh_sat, mh_bri;  // Farblicht
float elamp;     // Ecklicht ein/aus
float btemp;     // Temperatur (z.B. 22.5)
float bhumi;     // Feuchte (z.B. 55.0)
int last_pwr;

// Nur fuer Relais-Weiterleitung noetig — Wert ist bereits in der Variable
void HomeKitWrite(int dev, int var, float val) {
    if (dev == 0 && var == 0) {
        int pwr;
        pwr = 0;
        if (val > 0.0) { pwr = 1; }
        if (pwr != last_pwr) { tasm_power = pwr; last_pwr = pwr; }
    }
}

void EverySecond() {
    // Sensorwerte via UDP empfangen
    if (udpReady("btemp")) { btemp = udpRecv("btemp"); }
    if (udpReady("bhumi")) { bhumi = udpRecv("bhumi"); }

    // global Variablen senden automatisch bei Zuweisung — kein expliziter udpSend noetig
}

int main() {
    mh_pwr = 0.0; mh_hue = 0.0; mh_sat = 0.0; mh_bri = 50.0;
    elamp = 0.0; btemp = 22.0; bhumi = 50.0;
    last_pwr = -1;

    hkSetCode("111-11-111");
    hkAdd("Licht", HK_LIGHT);
    hkVar(mh_pwr); hkVar(mh_hue); hkVar(mh_sat); hkVar(mh_bri);
    hkAdd("Ecklicht", HK_OUTLET);          hkVar(elamp);
    hkAdd("Temperatur", HK_TEMPERATURE);    hkVar(btemp);
    hkAdd("Feuchte", HK_HUMIDITY);          hkVar(bhumi);
    hkStart();
    return 0;
}
```

#### Kopplung

1. Firmware mit `USE_HOMEKIT` kompilieren und flashen
2. TinyC-Programm mit `hkSetCode()` / `hkAdd()` / `hkStart()` kompilieren und hochladen
3. QR-Code unter `http://<Geraet>/hk` mit iPhone scannen
4. Bei Konfigurationsänderungen `hkReset()` einmalig ausführen, dann erneut koppeln

### Matter (ESP32 — benötigt USE_MATTER_C)

Matter ist die Alternative zu HomeKit und nutzt **denselben TinyC-Integrations-
Slot** (`TINYC_MATTER` ersetzt `TINYC_HOMEKIT` zur Build-Zeit — beide schließen
sich gegenseitig aus). Die reine C-Engine `matter_c` in der Firmware erledigt
die schwierigen Teile — Kopplung (SPAKE2+/PASE), das Interaction Model
(Read/Subscribe) und die Subscription-/Report-Engine. Ein `.tc`-Skript
*deklariert* nur das Matter-Gerät und *veröffentlicht* Attributwerte — kein
Firmware-Neubau, um das Gerät zu ändern.

#### Vordefinierte Matter-Konstanten

| Gruppe | Konstanten |
|---|---|
| Gerätetypen | `MATTER_PLUG` `MATTER_ONOFF_LIGHT` `MATTER_DIMM_LIGHT` `MATTER_TEMP_SENSOR` `MATTER_HUM_SENSOR` |
| Cluster-IDs | `CLUSTER_ONOFF` `CLUSTER_LEVEL` `CLUSTER_TEMP` `CLUSTER_HUM` `CLUSTER_POWER` `CLUSTER_ENERGY` |
| Attributtypen | `MTR_BOOL` `MTR_U8` `MTR_U16` `MTR_U32` `MTR_U64` `MTR_ENUM8` |

#### Matter-Funktionen

| Funktion | Beschreibung |
|---|---|
| `int matterAdd(geraetetyp)` | Endpunkt eines Gerätetyps hinzufügen; liefert die Endpunkt-ID (<0 bei Fehler). Die Pflicht-Cluster des Typs werden automatisch angehängt (z.B. `MATTER_PLUG` → OnOff → Relais 1) |
| `matterCluster(ep, clusterId)` | Cluster zu einem Endpunkt hinzufügen |
| `matterAttr(ep, cl, attr, typ)` | Attribut deklarieren (`typ` = `MTR_U32` usw.) |
| `matterSet(ep, cl, attr, wert)` | Attributwert veröffentlichen; Abonnenten werden im nächsten Loop benachrichtigt |
| `matterEvent(ep, cl, eventId, a, b)` | Ein Matter-**Ereignis** einreihen (im Unterschied zu einer Attributänderung) auf Endpunkt `ep`, Cluster `cl`. `eventId` ist die Ereignisnummer des Clusters, `a`/`b` sind zwei ganzzahlige Nutzdatenfelder. Ereignisse sind einmalige Meldungen — passend für einen Tastendruck oder einen Alarm, wo ein Zustandsattribut die falsche Form wäre. |
| `int matterGet(ep, cl, attr)` | Zwischengespeicherten Attributwert lesen (0 falls nicht vorhanden) |
| `matterName(ep, "label")` | Endpunkt benennen, damit ein Controller ihn mit diesem Titel anzeigt (siehe *Endpunkte benennen* unten) |
| `int matterStart()` | Bewerben + Kopplung annehmen. Liefert 0=ok |
| `matterReset()` | Datenmodell auf den Root-Knoten zurücksetzen (vor eigener Deklaration aufrufen) |

OnOff (Cluster `CLUSTER_ONOFF`) auf einem Plug-/Light-Endpunkt steuert
automatisch Relais 1 — die Firmware wendet On/Off/Toggle auf den realen GPIO an.

#### Endpunkte benennen (`matterName`)

Reines Matter kennt keinen Namen pro Endpunkt, daher erscheint ein Knoten mit
mehreren Endpunkten in Apple Home als *"Temperatursensor 1 … N"*.
`matterName(ep, "label")` macht den Knoten zu einer Matter-**Bridge**, sodass
jeder Endpunkt mit eigenem Titel erscheint: der erste Aufruf legt einen
**Aggregator**-Endpunkt an, der benannte Endpunkt wird zum **Bridged Node** und
trägt einen Bridged-Device-Basic-Information-`NodeLabel`.

```c
e = matterAdd(MATTER_TEMP_SENSOR);
matterName(e, "Buero Temp");          // erscheint als "Buero Temp" statt "Temperatursensor 1"
```

- **Nach** `matterAdd` für diesen Endpunkt aufrufen; pro Endpunkt optional
  (unbenannte Endpunkte bleiben einfach); idempotent (zum Umbenennen erneut).
- Labels sind ASCII — ein String-Literal speichert ein Byte pro Zeichen, Umlaute
  würden Latin-1 statt UTF-8 erzeugen; ASCII verwenden (`"Buero"`) und bei
  Bedarf im Controller in `Büro` umbenennen.
- Eine Bridge ändert die Knotenidentität → ein bereits gekoppelter Knoten muss
  im Controller **entfernt und neu hinzugefügt** werden, um die Namen zu übernehmen.

#### Farblichter (Extended Color Light)

Für Farblichter gibt es noch keine benannten Konstanten — die rohen Matter-IDs
verwenden: Gerätetyp **`0x010D`** (Extended Color Light) und Cluster **`0x0300`**
(Color Control). Die Firmware verarbeitet `LevelControl` (`CLUSTER_LEVEL`,
Helligkeit) und `ColorControl` (`0x0300`, Hue/Saturation) vom Controller und
schreibt sie ins Datenmodell; dein `MatterInvoke()` liest die Werte dann mit
`matterGet()` zurück und färbt eine LED mit `rgbLed()`. ColorControl-Attribute:
`0` = CurrentHue, `1` = CurrentSaturation (beide 0..254).

Siehe **`examples/matter_rgb.tc`** für ein vollständiges Dual-Endpunkt-Gerät
(On/Off-Steckdose + HSV-Farblicht auf einer On-Board-WS2812) und
**`examples/rgb_selftest.tc`** für einen Controller-freien Test der Farb-Pipeline.

#### MatterInvoke-Callback (Optional)

Definiere `MatterInvoke(ep, cluster, cmd)`, um Controller-Befehle selbst zu
behandeln (das Matter-Gegenstück zu `HomeKitWrite`). Ist die Funktion
vorhanden, **gehört der Befehl deinem Skript** — das eingebaute OnOff→Relais-
Standardverhalten tritt zurück, also kein doppeltes Umschalten. Weglassen, um
das automatische Relaisverhalten zu behalten.

```c
void MatterInvoke(int ep, int cluster, int cmd) {
    if (cluster == CLUSTER_ONOFF) {
        if (cmd == 2) { tasm_power = 1 - tasmPower(0); }  // Umschalten
        else          { tasm_power = cmd; }               // 0=Aus, 1=Ein
    }
}
```

#### Beispiel — Steckdose + Leistungssensor

```c
int ep;
int watts, tick;

void EverySecond() {
    // Echter Zaehler: watts = (int)sensorGet("ENERGY#Power");  // oder smlGet("Power")
    tick = tick + 1; watts = (tick * 13) % 250;            // Demo-Saegezahn
    matterSet(ep, CLUSTER_POWER, 0, watts);                 // ActivePower
}

int main() {
    matterReset();                          // sauberer Start (nur Root-Knoten)
    ep = matterAdd(MATTER_PLUG);            // Endpunkt + OnOff-Cluster -> Relais 1
    matterCluster(ep, CLUSTER_POWER);      // Electrical Power Measurement
    matterAttr(ep, CLUSTER_POWER, 0, MTR_U32);
    matterStart();                          // bewerben + Kopplung annehmen
    return 0;
}
```

#### Kopplung

1. Firmware mit `USE_MATTER_C` (`-DTINYC_MATTER`) kompilieren und flashen
2. TinyC-Programm mit `matterAdd()` / `matterStart()` kompilieren und hochladen
3. Mit einem beliebigen On-Network-Matter-Controller koppeln (chip-tool,
   Apple Home, …); die Kopplungsinfo wird unter `http://<Geraet>/mt` angezeigt

> Status: an allen drei großen Ecosystemen am Gerät verifiziert. Die
> Datenmodell-Skripting-API (`matter*`) und der `MatterInvoke`-Callback sind
> aktiv; der CSA-Referenz-Controller **chip-tool**, **Apple Home**, **Google
> Home** und **Amazon Alexa** koppeln und steuern den Knoten über IPv6 (PASE →
> Attestation → CSR → AddNOC → CASE), und die Fabric bleibt über Neustarts
> erhalten. Die operative Discovery wird spezifikationskonform unter
> `_matter._tcp` beworben; Multi-Fabric / mehrere gleichzeitige operative
> Sessions werden unterstützt.
>
> Seit **v1.6.28 koppelt und steuert die volle gemischte Bridge** (Aktoren +
> Sensoren, `matter_home_bridge.tc`) **auch unter Alexa**, auf einem Knoten —
> der frühere Rat, für Alexa in einen Lampen-Knoten + einen Sensor-Knoten zu
> teilen, ist **hinfällig** (das war ein False-Negative durch veraltete
> Firmware; ein frisch verifizierter Flash koppelt die volle Bridge). Die
> Bind/Unbind-Buttons und der On-Device-QR liegen unter `http://<Geraet>/mt`.

#### Eingebaut oder als Plugin (`MATTERF`)

Die Matter-Engine gibt es in zwei Formen, und eine Firmware kann beide
enthalten:

- **Eingebaut** — `USE_MATTER_C` übersetzt `matter_c` in die Firmware.
- **Binär-Plugin `MATTERF`** — dieselbe Engine als BinPlugin
  (`MATTERF_32.bin` für ESP32/S3, `MATTERF_32r.bin` für C3/C6/P4), hochgeladen in
  eine Plugin-Partition (`chkpt aN`, dann Upload über die Weboberfläche).
  Schritt für Schritt: [docs/MATTER_PLUGIN_DE.md](docs/MATTER_PLUGIN_DE.md).

Seit 1.6.70 hat nur noch der S3-Testbau die Engine eingebaut; die Testbauten
für C3, C6 und P4 sind Nur-Plugin (`-DUSE_MATTER_C_PLUGIN_ONLY`).

Beim Booten wählt die Firmware: Ist ein Modul `MATTERF`
geladen, wird es benutzt, sonst die eingebaute Engine. Das Protokoll sagt,
welche (`MTR: using the Matter plugin (MATTERF)` / `…built-in…`). Die
Skripte sind für beide gleich. `-DUSE_MATTER_C_PLUGIN_ONLY` baut eine
Firmware, die nur den Verteiler und keine eingebaute Engine hat.

| | Eingebaut | Plugin `MATTERF` |
|---|---|---|
| Flash, ESP32 / S3 (Xtensa) | +47.596 B in der Firmware | 61.348 B in der Plugin-Partition |
| Flash, C3 (RISC-V) | +51.486 B in der Firmware | 56.988 B in der Plugin-Partition |
| Statisches RAM | 33,5 KB, immer — auch auf Geräten ohne Matter | keins |
| Heap im Betrieb | der Kontext, belegt bei `matterStart` | 71.332 B, belegt beim Laden des Plugins (angezeigt in `mdir` / auf der Plugin-Seite) |
| Aktualisieren | Firmware-OTA | neues `MATTERF` hochladen (vorher entladen: `deiniz N`, `unlink N`) |

Gemessen am 27.09.2026; Plugin mit `-Os` gebaut, beide Varianten passen in
eine 64-KB-Plugin-Partition. Auf einem C3 ohne PSRAM sinkt der freie Heap mit
laufendem Plugin von 173 KB auf etwa 88 KB (größter freier Block ~70 KB).

**Eingebaut — Vorteile:** keine Plugin-Partition, nichts hochzuladen, in
Summe 6–14 KB weniger Flash (C3 / Xtensa). **Nachteile:** jedes Gerät mit dieser
Firmware zahlt den Flash und die 33,5 KB statisches RAM, ob es Matter nutzt
oder nicht; eine Korrektur braucht ein Firmware-Update.

**Plugin — Vorteile:** die Firmware bleibt etwa 50 KB kleiner, und Matter
kommt nur auf die Geräte, die es brauchen; Aktualisieren ohne Firmware-OTA;
Entladen gibt das ganze RAM zurück; läuft auf ESPs ohne PSRAM (auf einem C3
getestet). **Nachteile:** braucht eine Plugin-Partition von mindestens 64 KB
und die Plugin-Datei für die passende CPU; in Summe etwas mehr Flash; braucht
einen zusammenhängenden Heap-Block von ~70 KB — deshalb wird er beim Booten
belegt, später auf einem zerstückelten Heap geladen kann das scheitern.

#### Vordefinierte Datei-Konstanten

Für `fileOpen()` stehen folgende Kurzformen zur Verfügung:

| Konstante | Wert | Beschreibung |
|-----------|------|-------------|
| `r` | 0 | Lesen |
| `w` | 1 | Schreiben |
| `a` | 2 | Anhängen |

```c
int f = fileOpen("/daten.csv", r);   // statt fileOpen("/daten.csv", 0)
f = fileOpen("/log.txt", a);          // statt fileOpen("/log.txt", 2)
```

### Plugin-Abfrage

| Funktion | Beschreibung |
|----------|-------------|
| `int pluginQuery(char dst[], int index, int p1, int p2)` | Binäres Plugin abfragen. Gibt Ergebnis zurück und schreibt optionale String-Antwort in `dst` |
| `int bcall(char name[], char buf[], int len)` | Eine benannte Funktion aufrufen, die eine geladene **Binärbibliothek** (blib) bereitstellt — z. B. `bcall("mb_crc16", buf, 6)` für eine Modbus-CRC16 über `buf`. Die Funktion arbeitet auf dem Byte-Puffer und liefert ein int-Ergebnis. Setzt voraus, dass die passende `.blib` geladen ist. |
| `float fcall("name", float a, float b)` | Das Float-Gegenstück zu `bcall`: eine benannte blib-Funktion aufrufen, die zwei Floats nimmt und einen Float liefert — z. B. eine Kennlinie oder einen Filterschritt in nativem Code. Liefert `0.0`, wenn der Build keine BinPlugin-Unterstützung hat. |

### Cross-VM Share-Tabelle (ESP32)

Treiber-globaler benannter Schlüssel/Wert-Speicher mit Mutex-Schutz, über den zwei oder mehr TinyC-Slots Skalare und kurze Strings austauschen können. Sinnvoll, wenn ein Programm einen einzelnen Slot sprengt (`TC_MAX_PROGRAM = 128 KB`) und auf zwei Slots aufgeteilt wird, oder wenn mehrere kooperierende Programme Zustand austauschen sollen — ohne Umweg über MQTT oder Dateisystem.

Kapazität (per `user_config_override.h` änderbar): **`TC_SHARE_MAX = 32`** Einträge · **`TC_SHARE_KEY_LEN = 16`** Zeichen Schlüssel · **`TC_SHARE_STR_LEN = 64`** Zeichen Wert. Worst-Case-Speicher ≈ 2,6 KB DRAM. Mutex wird beim ersten Zugriff angelegt.

| Funktion | Beschreibung |
|---|---|
| `void shareSetInt(char key[], int v)`     | Integer-Wert für `key` setzen (Eintrag wird angelegt, Typ überschrieben) |
| `void shareSetFloat(char key[], float v)` | Float-Wert für `key` setzen |
| `void shareSetFloatKey(char key[], float v)` | Wie `shareSetFloat`, aber der Schlüssel darf aus einem **zur Laufzeit** erzeugten `char[]` stammen (mit `sprintf` gebaut, aus einer Datei gelesen, …) statt aus einem Literal. Für berechnete Schlüssel, z. B. einen Eintrag je Kanal. |
| `void shareSetStr(char key[], char v[])`  | String-Wert für `key` setzen (auf `TC_SHARE_STR_LEN` gekürzt) |
| `int shareGetInt(char key[])`             | Integer lesen; **0** wenn Schlüssel fehlt oder falscher Typ |
| `float shareGetFloat(char key[])`         | Float lesen; **0.0** wenn fehlend |
| `int shareGetStr(char key[], char dst[])` | String nach `dst` lesen; gibt kopierte Zeichen zurück, **0** + leerer `dst` wenn fehlend |
| `int shareHas(char key[])`                | **1** wenn Schlüssel existiert, sonst **0** |
| `int shareDelete(char key[])`             | Eintrag löschen; **1** wenn vorhanden, **0** sonst |

**Schlüssel-Beschränkung:** jedes `key`-Argument muss ein **String-Literal** sein (zu einem Konstantenpool-Index zur Compilezeit aufgelöst). Variable Schlüssel werden nicht unterstützt. Schlüssel sind Groß-/Kleinschreibung-relevant.

**Semantik fehlender Schlüssel:** Lesezugriffe lösen niemals einen Fehler aus. `shareHas()` unterscheidet "Schlüssel fehlt" von "Schlüssel existiert mit Wert 0". Erneutes `shareSet*` mit anderem Typ überschreibt den Eintrag stillschweigend.

**Beispiel — Slot 0 Schreiber + Slot 1 Leser:**
```c
// Slot 0 (Schreiber)
int counter = 0;
void EverySecond() {
    counter = counter + 1;
    shareSetInt("counter", counter);
    shareSetFloat("kwh", counter * 0.1);
    char nm[32];
    sprintf(nm, "tick=%d", counter);
    shareSetStr("name", nm);
}
int main() { return 0; }
```
```c
// Slot 1 (Leser)
void Command(char cmd[]) {
    if (strcmp(cmd, "ALL") == 0) {
        int   c = shareGetInt("counter");
        float f = shareGetFloat("kwh");
        char  n[32];
        shareGetStr("name", n);
        char r[160];
        sprintf(r, "counter=%d kwh=%.1f name=%s", c, f, n);
        responseCmnd(r);
    } else {
        responseCmnd("RDR: ALL");
    }
}
int main() { addCommand("RDR"); return 0; }
```

#### shareDump() *(seit 1.6.2)*

Reine Diagnose — läuft die gesamte `tc_share_table[]` unter dem Share-Mutex
ab und protokolliert jeden belegten Eintrag über `AddLog`. Liefert der
aufrufenden VM die Anzahl der belegten Einträge. Nur lesend, ohne Allokation.

```c
int n = shareDump();
// → Tasmota-Log:
//   TCC: share[0] key="brutto"    type=FLT value=25.290000
//   TCC: share[3] key="price"     type=FLT value=12.605000
//   TCC: share[5] key="soc"       type=INT value=87
//   TCC: share[12] key="disp_html" type=STR value="<table>..."
//   TCC: shareDump: 8/32 live entries
```

Hilfreich, um Ungereimtheiten beim Austausch zwischen VMs zu klären: Ist der
Schreibzugriff wirklich angekommen? Unter welchem Index? Mit welchem Typ und
Wert? Erspart es, die Firmware zum Nachsehen mit Debug-Ausgaben zu versehen.

#### dumpPersist() *(seit 1.6.9)*

Das Gegenstück zu `shareDump()` für die Persist-Schicht. Protokolliert jeden
`persist`-Eintrag — globalen Index, Slot-Anzahl und die rohen int32-Wörter
(16 je Zeile, damit lange Arrays nicht stillschweigend abgeschnitten werden) —
dazu eine Kopfzeile mit dem `.pvs`-Dateinamen und dem FNV-1a-Layout-Hash.
Liefert die Anzahl der Persist-Einträge.

```c
int n = dumpPersist();
// → Tasmota-Log:
//   TCC: persistDump file="/bat_ctrl.pvs" hash=0x9F3A21C7 entries=12
//   TCC: persist p[0] i=4 n=1 @0:42
//   TCC: persist p[1] i=6 n=40 @0:1078530011,1067030938,...   (16 je Zeile)
//   TCC: persist p[1] i=6 n=40 @16:...
```

**Hauptzweck — sichern vor einem Flash mit Layout-Änderung.** Das Hinzufügen,
Entfernen oder Umsortieren IRGENDEINER `persist`-Variablen macht die gesamte
`.pvs` ungültig und setzt beim nächsten Start **alle** Persist-Werte auf die
Vorgaben zurück (nicht nur die geänderten). `dumpPersist()` aus einem
`Command()`-Handler aufrufen, die Log-Zeilen kopieren — fertig ist ein
bitgenauer Abzug zum späteren Wiederherstellen. Es werden bewusst rohe
int32-Wörter ausgegeben (nicht als Float formatiert), damit die
Wiederherstellung bitgenau bleibt, unabhängig davon, ob ein Slot einen int
oder einen float hält — Persist speichert keinen Typ je Slot. Einmalige
Diagnose; belastet die serielle Ausgabe stark wie `shareDump()`.

### Symmetrische Kryptografie (ESP32)

AES-128 (ECB + CBC), HMAC-SHA256, SHA-256 sowie Hex⇄Binär-Helfer — auf Basis
von mbedtls (für HTTPS / MQTT-TLS ohnehin eingebunden, also ohne zusätzlichen
Flash-Bedarf). Alle Operationen arbeiten an Ort und Stelle auf TinyC-Puffern
(`char[]` oder gepacktem `byte[]`). Auf dem ESP8266 liefern die Rumpffunktionen
`0` bzw. tun nichts.

Motivierender Anwendungsfall: TinyC-Skripte, die das **lokale Tuya-Protokoll**
sprechen (v3.3 = AES-128-ECB + CRC32), damit sich per Smart Life gesteuerte
Geräte (Pool-Wärmepumpen, Steckdosen, Schalter, Luftentfeuchter) direkt aus
Tasmota heraus bedienen lassen, ohne den Umweg über die Cloud — siehe
`examples/pool_pump.tc`. Ebenso nützlich für signierte REST-Schnittstellen
(HMAC-SHA256), verschlüsselte SML-Dekoder und Fingerabdrücke je Gerät bei
MQTT-TLS.

| Funktion | Beschreibung |
|---|---|
| `int aesEcb(char key[], char data[], int enc_flag)` | AES-128-ECB auf **einem 16-Byte-Block** an Ort und Stelle. `key` muss genau 16 Byte lang sein. `enc_flag`: 1=verschlüsseln, 0=entschlüsseln. Liefert 1=ok, 0=Fehler. Für mehrere Blöcke in einer `for`-Schleife über 16-Byte-Abschnitte aufrufen |
| `int aesCbc(char key[], char iv[], char data[], int len, int enc_flag)` | AES-128-CBC an Ort und Stelle. `key` und `iv` je 16 Byte. `len` muss ein Vielfaches von 16 sein. Liefert 1=ok, 0=Fehler |
| `int hmacSha256(char key[], int klen, char data[], int dlen, char out[])` | HMAC-SHA256. `key` ≤ 1024 B, `data` ≤ 4 KB, `out` muss ≥ 32 B sein. Liefert 1=ok |
| `int sha256(char data[], int dlen, char out[])` | SHA-256 von `data[0..dlen-1]` nach `out[0..31]`. Liefert 1=ok |
| `int md5(char data[], int dlen, char out[])` | MD5 von `data[0..dlen-1]` nach `out[0..15]` (16-Byte-Prüfsumme). Liefert 1=ok, 0=Fehler (auch wenn MD5 in der mbedtls-Konfiguration abgeschaltet ist). Für altbestehende Schlüsselableitungen (z. B. den Tuya-BLE-Handschlag) — nicht für neue Sicherheitsentwürfe |
| `int hex2bin(char hex[], int hex_len, char out[])` | Hex-Zeichenkette → Bytes dekodieren. Liefert die geschriebenen Bytes (= `hex_len / 2`). Eine ungerade `hex_len` wird durch Abschneiden des letzten Halbbytes toleriert |
| `int bin2hex(char bin[], int bin_len, char out[])` | Bytes → Hex-Zeichenkette (klein geschrieben) kodieren. Schreibt `bin_len * 2` Zeichen plus NUL-Abschluss. Liefert die geschriebenen Zeichen (ohne NUL) |
| `int rsaEncrypt(char n_b64url[], char e_b64url[], char plaintext[], char out_hex[])` | RSA-Verschlüsselung nach PKCS#1 v1.5 (Typ 2) von `plaintext` mit dem öffentlichen Schlüssel (`n`,`e`), beide **base64url**-kodiert wie in einem JWK. Schreibt Hex in Kleinbuchstaben nach `out_hex` und liefert dessen Länge, -1 bei Fehler. Nutzt `br_rsa_public` von BearSSL; die Typ-2-Auffüllung baut die Firmware. Für die Anmeldung an Cloud-Schnittstellen, die ein RSA-verpacktes Geheimnis erwarten. |

**Puffer-Konvention:** Ein TinyC-`char[]` belegt ein Byte je int32-Slot — nur die
unteren 8 Bit werden genutzt. Ein `byte[]` liegt gepackt und wird von denselben
Funktionen direkt angenommen. Längen sind Byte-Angaben und müssen in die
zugewiesene Kapazität der Referenz passen.

**Grenzen:** AES-CBC belegt je Aufruf bis zu 4 KB. HMAC/SHA sind auf 1024 B
Schlüssel und 4 KB Daten je Aufruf begrenzt — größere Nutzlasten müssen in
Abschnitten gehasht werden.

**Noch nicht verfügbar:** AES-GCM, ECDH (Tuya v3.4 braucht beides — die meisten
Smart-Life-Geräte sind noch v3.3, das ist also selten ein Hindernis).

```c
// Beispiel — einen JSON-Befehl fuer ein Tuya-v3.3-Geraet verschluesseln
char key[16];                            // 16-Byte-AES-Schluessel
char body[64];                           // PKCS#7-aufgefuellter Klartext (JSON-Befehl)
strcpy(key, "u9eUO{aw1Kxc}uk^");
int n = strlen(body);
// auf 16 auffuellen
int pad = 16 - (n & 15);
for (int i = 0; i < pad; i = i + 1) body[n + i] = pad;
n = n + pad;
// blockweise verschluesseln (ECB)
for (int b = 0; b < n; b = b + 16) {
    aesEcb(key, body + b, 1);            // 1 = verschluesseln; an Ort und Stelle
}

// Beispiel — eine HMAC-SHA256-Signatur pruefen
char key[32];
char data[256];
char expected_sig[32];                   // ueber die Leitung empfangene Signatur
char actual_sig[32];
hmacSha256(key, 32, data, strlen(data), actual_sig);
int ok = 1;
for (int i = 0; i < 32; i = i + 1) {
    if (actual_sig[i] != expected_sig[i]) { ok = 0; break; }
}
```

### Bluetooth LE (ESP32)

> **Hinweis:** BLE läuft auf dem ursprünglichen ESP32, S3, C3, C5 und C6 sowie auf dem P4 über
> dessen Begleitchip C6. Nicht verfügbar ist es auf dem ESP8266, dem S2 (kein Bluetooth-Funkteil)
> und bisher dem S31. Mit Bluetooth-**Classic**-Geräten (seriell/SPP, z. B. viele OBD-Adapter und
> SMA-Wechselrichter) kann BLE nicht sprechen; dafür braucht es
> [Bluetooth Classic](#bluetooth-classic--spp-nur-ursprünglicher-esp32-benötigt-use_tinyc_spp)
> und damit einen ursprünglichen ESP32.

BLE-Advertisements scannen, als GATT-**Client** agieren (verbinden / lesen / schreiben / Notifications
abonnieren) oder einen GATT-**Server** betreiben (als Peripheral werben, sodass sich ein Handy mit dem
Gerät verbindet). Baut auf Tasmotas Common-BLE-Treiber (`xdrv_79`) auf und teilt sich daher ein
Funkmodul mit den MI32-/iBeacon-Scannern. **Benötigt eine Firmware mit `USE_TINYC_BLE`** (zieht
`USE_BLE_ESP32` ≈ **+292 KB Flash / +9 KB RAM** nach). Ohne dieses Flag ist jeder BLE-Builtin ein
No-op und liefert einen Sentinel-Wert (`0` / `-1`). Nur ESP32-Familie (kein ESP8266). Der erste
`bleScan()` / `bleServer()` aktiviert BLE zur Laufzeit — kein `SetOption115` nötig.

**Threading:** Advertisement- und GATT-Completion-Callbacks laufen auf dem NimBLE-/Haupt-Task, nie auf
der VM. Sie schreiben in kleine Puffer; dein Skript leert sie in `TaskLoop()` — die API ist also
**nicht-blockierend** (pollen, nicht warten).

**Scannen / beobachten** — einen Scan starten, dann die gepufferten Adverts einzeln abholen:

| Funktion | Beschreibung |
|---|---|
| `int bleScan(int ms)` | Adverts in einen Ring aufnehmen. `ms` > 0 stoppt automatisch nach so vielen ms; `ms = 0` läuft bis `bleScanStop()`. Leert die Queue. Liefert 1 |
| `int bleScanStop()` | Aufnahme stoppen. Liefert 1 |
| `int bleNext()` | Das nächste Advert aus der Queue in den „aktuellen" Slot holen. Liefert 1, wenn eines vorhanden war, 0 bei leerer Queue. Danach die Getter unten für das aktuelle Advert aufrufen |
| `int bleMac(char buf[])` | Die 6 MAC-Bytes des aktuellen Adverts in `buf[0..5]` schreiben (Anzeige-Reihenfolge, MSB zuerst). Liefert 6 |
| `int bleAddrType()` | Adresstyp des aktuellen Adverts: 0 = public, 1/2/3 = random. Zum Verbinden nötig |
| `int bleRssi()` | RSSI des aktuellen Adverts in dBm (negativ) |
| `int bleName(char buf[])` | Den lokalen Namen des Adverts in `buf` kopieren (NUL-terminiert). Liefert die Länge (0 falls keiner) |
| `int bleMfg(char buf[])` | Die herstellerspezifischen Daten-Bytes in `buf` kopieren. Liefert die Länge. Die ersten beiden Bytes sind die Company-ID, Little-Endian (z. B. `buf[0]=0xD0, buf[1]=0x06` → 0x06D0) |

**GATT-Client** — ein Ziel setzen, dann eine Lese- oder Schreib-Transaktion starten und auf Abschluss
pollen. Jede Transaktion ist ein Verbinden → (optional Schreiben) → (optional Abonnieren-und-eine-
Notification-abwarten) → Trennen:

| Funktion | Beschreibung |
|---|---|
| `int bleTarget(char mac[], int addrtype, int svc16)` | GATT-Ziel setzen: 6 MAC-Bytes (Anzeige-Reihenfolge, wie von `bleMac()`), Adresstyp (von `bleAddrType()`) und die 16-Bit-Service-UUID (z. B. `0x180D`). Liefert 1 |
| `int bleReadStart(int notify16)` | Mit dem Ziel verbinden, die Notify-Charakteristik `notify16` des Service abonnieren und auf eine Notification warten. Liefert 1 = gestartet, < 0 = busy/Fehler. `bleDone()` pollen |
| `int bleWriteStart(int chr16, char buf[], int len)` | Mit dem Ziel verbinden und `buf[0..len-1]` in die Charakteristik `chr16` schreiben. Liefert 1 = gestartet, < 0 = busy/Fehler. `bleDone()` pollen |
| `int bleDone()` | Die laufende Transaktion pollen: 0 = läuft noch, > 0 = fertig (der Wert ist die Ergebnislänge in Bytes), < 0 = fehlgeschlagen (negativer xdrv_79-Statuscode, z. B. -5 = Service nicht gefunden, -8 = Notify-Timeout, -11 = Verbindung fehlgeschlagen) |
| `int bleResult(char buf[])` | Nach `bleDone() > 0` die empfangenen Notification-/Lese-Bytes in `buf` kopieren. Liefert die Länge |

Es ist immer nur eine GATT-Transaktion gleichzeitig in Bearbeitung (ein einziger Half-Duplex-Slot).
Geräte mit **random**-Adresse wechseln diese zwischen Sitzungen — jedes Mal neu per Hersteller-ID /
Name suchen und mit der aktuell beworbenen Adresse verbinden; die MAC niemals fest verdrahten.

**Diagnose:** Der Konsolenbefehl `BLEDebug 1` lässt den Common-BLE-Treiber die tatsächlichen Services
+ Charakteristiken eines Geräts ausgeben, wenn ein angeforderter Service nicht gefunden wird —
praktisch bei der Inbetriebnahme eines neuen Geräts mit unbekannten UUIDs.

Siehe `examples/ble_scan.tc` für einen vollständigen Scanner mit Geräte-Filter-Vorlage.

```c
// Eine Notification von einem BLE-Peripheral lesen (Service 0x180D, Notify-Char 0x2A37)
char nm[40]; int mac[8]; char frame[40]; int st;

int main() { st = 0; bleScan(0); return 0; }       // Scan starten

void TaskLoop() {
  if (st == 0) {                                    // per Name finden, dann verbinden
    if (bleNext()) {
      bleName(nm);
      if (strFind(nm, "MyDevice") >= 0) {
        bleMac(mac); int t = bleAddrType();
        bleScanStop();
        bleTarget(mac, t, 0x180D);
        if (bleReadStart(0x2a37) == 1) { st = 1; }
      }
    }
  } else if (st == 1) {                             // auf die Notification warten
    int d = bleDone();
    if (d > 0) {
      int n = bleResult(frame);
      char m[64]; sprintf(m, "got %d bytes, b0=%02x", n, frame[0]); addLog(m);
      st = 2;
    } else if (d < 0) { st = 0; bleScan(0); }       // fehlgeschlagen — neu scannen
  }
  delay(250);
}
```

**BLE-„SPP“ — eine bleibende Verbindung** für Geräte, die *strömen* (BlueRadios/BRSP-Module,
Nordic-UART-artige Peripherie, Seriell-über-BLE-Adapter). Der GATT-Client oben verbindet,
führt **eine** Operation aus und trennt wieder — richtig für eine Waage, die aufwacht,
meldet und schläft; falsch für einen fortlaufenden Datenstrom, bei dem die Verbindung
abrisse, bevor der zweite Messwert ankommt. Diese Aufrufe halten die Verbindung offen, bis
man sie schließt. UUIDs sind hier **Zeichenketten** (16 Bit `"180a"` oder volle 128 Bit),
anders als die int16-`svc16`/`chr16` der Einmal-Familie, die eine 128-Bit-UUID gar nicht
adressieren kann — und genau die benutzt ein proprietärer serieller Dienst fast immer.

| Funktion | Beschreibung |
|---|---|
| `int bleSppTarget(char mac[], int addrtype, "svc-uuid")` | Bleibendes Ziel setzen: 6 MAC-Bytes, Adresstyp, Service-UUID als **Zeichenketten-Literal**. Liefert 1 |
| `int bleSppConnect()` | Verbinden und den Dienst auflösen. **Blockiert** bis zu einigen Sekunden — nur aus `TaskLoop()`. 1 = verbunden, 0 = nicht |
| `int bleSppState()` | 1 solange verbunden *und* benutzbar, sonst 0. Wird auch 0, wenn die Gegenstelle die Verbindung fallen lässt |
| `int bleSppSub("notify-uuid")` | Die Charakteristik abonnieren, auf der das Gerät benachrichtigt. Liefert 1 |
| `int bleSppAvailable()` | Wartende Bytes im Empfangsring |
| `int bleSppRead(char buf[], int max)` | Bis zu `max` Bytes nach `buf` abholen. Liefert die Anzahl. Blockiert nie |
| `int bleSppWrite("chr-uuid", char buf[], int len)` | In eine Charakteristik schreiben, **ohne die Verbindung zu trennen**. Liefert 1 |
| `int bleSppClose()` | Trennen |
| `int bleGattDump(char mac[], int addrtype, char out[])` | Einmalig: verbinden, alle Dienste und Charakteristiken mit ihren Eigenschaften (`R`/`W`/`w`/`N`/`I`) als Text auflisten, trennen. Liefert die Textlänge |

#### Rohe Werbung (Broadcast, ohne Verbindung) — ABI 36

Statt zu verbinden, ein rohes BLE-Werbepaket *senden*. Das ist ein Sender, kein Client — damit lässt
sich ein Beacon oder eine BLE-Fernbedienung nachbilden.

| Signatur | Bedeutung |
|---|---|
| `int bleAdvRaw(byte addr[6], byte data[], int len, int ms)` | `data` (`len` ≤ 31 B rohe AD-Strukturen) als `ADV_NONCONN_IND` von der Zufallsadresse `addr` (höchstwertiges Byte zuerst) für `ms` ms (≤ 10000) senden. `ms = 0` oder `len = 0` stoppt. Liefert 1 |
| `int bleAdvBusy()` | 1 solange das letzte `bleAdvRaw` noch sendet, sonst 0 |

⚠️ **`BLEMode 1` ist nötig.** Tasmotas voreingestellte Dauersuche hält den Controller, und der
Adresswechsel wird mit `BLE: bleAdvRaw failed rc=524` (HCI „command disallowed") abgelehnt. Einmal
`BLEMode 1` (Suche nur auf Anfrage) setzen — ein Programm kann das selbst mit `tasmDefer("BLEMode 1")`
in `main()`. Braucht `SetOption115 1` und eine `USE_TINYC_BLE`-Firmware.

Mehrere Pakete mit `Every50ms()` + `bleAdvBusy()` nacheinander senden: den nächsten Schritt erst
starten, wenn der vorige fertig ist. `examples/ble_lamp_replay.tc` spielt aufgezeichnete Tastendrücke
zweier HF1630E-Deckenlampen-Fernbedienungen („HFKJ") ab (die Lampe prüft den Zähler nicht, ein
aufgezeichneter Druck lässt sich beliebig oft wiederholen; jede Fernbedienung ist an ihre eigene Lampe
gebunden).

**Bei jedem unbekannten Gerät zuerst `bleGattDump()` laufen lassen.** Eine proprietäre UUID
steht in keinem Datenblatt — man muss das Gerät fragen. `examples/ble_gatt_explore.tc`
verpackt das in drei Konsolenkommandos (scannen → MAC wählen → auslesen).

Scharfe Kanten, jede davon hat echte Fehlersuchzeit gekostet:

* **`bleSppConnect()` liefert 0, solange der BLE-Stapel nicht oben ist.** Beim ersten Aufruf
  nach dem Start ist das normal und kein Fehler — einfach erneut versuchen. Keine
  blockierende Sechs-Versuche-Schleife in ein Programm bauen, das nebenbei einen Sensor
  bedient: jeder Fehlversuch blockiert sekundenlang.
* **Den Rückgabewert von `bleSppWrite()` prüfen — und die LÄNGE mitloggen.** Ein `#define`,
  dessen Wert eine Zeichenkette ist, übersteht die Übergabe durch einen `char[]`-**Parameter**
  nicht; ein direkt hingeschriebenes Literal schon. Ein 29 Byte langer Befehl wurde auf diesem
  Weg still zu einem 1-Byte-Befehl, und das Schreiben meldete trotzdem Erfolg, weil es
  *irgendetwas* geschrieben hatte. Lange Befehle zur Laufzeit mit `sprintf` bauen.
* Schreibvorgänge, die länger als die ausgehandelte MTU sind, werden automatisch zerlegt
  (eine serielle Brücke kümmert sich nicht um Schreibgrenzen) — ein ganzer Befehl darf also
  in einem Aufruf übergeben werden.
* **`CleanUp()` MUSS `bleSppClose()` aufrufen.** `TinyCStop` beendet nur das *Skript* — die
  Verbindung bleibt in der Firmware offen und ihre Benachrichtigungen laufen weiter. Ein
  neues `.tcb` hochzuladen, während ein paar hundert Pakete je Sekunde auf einen
  abgeschalteten Flash-Cache treffen, löst den Interrupt-Watchdog aus.
* **Der Durchsatz ist begrenzt.** An einem BRSP-Modul über 40-Sekunden-Fenster gemessen: 223
  Sätze/s kamen an, wo 256/s angefordert waren (12,8 % zu wenig, mit Synchronfehlern); 185/s
  bei 200 (7,6 %, ohne Synchronfehler). Wenn die Gegenstelle eine Abtastrate wählen lässt,
  lieber eine verlangen, die die Verbindung trägt, statt Daten zu verlieren.
* Die Rate der Gegenstelle nicht annehmen — **messen** und die Anzeige dem gemessenen Wert
  folgen lassen.

```c
// Serielle Peripherie: einmal verbinden, dann fortlaufend lesen
#define SVC   "da2b84f1-6279-48de-bdc0-afbea0226079"
#define TX    "18cda784-4bd3-4370-85bb-bfed91ec86af"   // hier benachrichtigt das Gerät
#define RX    "bf03260c-7205-4c25-af43-93b1c299d159"   // hier schreiben wir
int  mac[6];
char rx[256];
int  an;

int main() {
    mac[0] = 0xEC; mac[1] = 0xFE; mac[2] = 0x7E;
    mac[3] = 0x10; mac[4] = 0xE1; mac[5] = 0xEF;
    bleSppTarget(mac, 0, SVC);
    return 0;
}

void TaskLoop() {
    if (!an) {
        if (!bleSppConnect()) { delay(3000); return; }   // Stapel noch nicht oben, oder Gegenstelle weg
        if (!bleSppSub(TX))   { delay(3000); return; }
        char hallo[] = "VS\r";
        bleSppWrite(RX, hallo, strlen(hallo));
        an = 1;
        return;
    }
    if (!bleSppState()) { an = 0; return; }              // Gegenstelle hat getrennt
    int n = bleSppAvailable();
    if (n > 0) {
        if (n > 255) { n = 255; }
        int got = bleSppRead(rx, n);
        // ... hier den Bytestrom auswerten ...
    }
    delay(10);
}

void CleanUp() { bleSppClose(); }   // nicht optional — siehe oben
```

Ein durchgearbeitetes Beispiel (Rahmen, Neusynchronisation, Skalierung, Live-Kurve) ist
`examples/variograf_ekg.tc`; `examples/max30102.tc` zeigt dieselbe Quelle kombiniert mit
einem zweiten Messkanal.

⚠️ Verbinden braucht eine deutlich bessere Verbindung als Scannen: bei −88 dBm wurde jeder
Versuch abgewiesen, bei −63 dBm klappte es sofort.

**GATT-Server (Peripheral)** — einen Service bewerben, sodass sich ein Handy (oder ein beliebiger
BLE-Central) mit dem Gerät verbindet und Daten austauscht — das übliche Handy-App-↔-IoT-Muster.
Einmalig konfigurieren (`bleServer` → `bleService` → `bleChar` × N → `bleServerStart`), dann zur
Laufzeit pollen/pushen. UUIDs sind Strings: 16-Bit (`"180a"`) oder vollständige 128-Bit
(`"6e400001-…"`). Charakteristik-Eigenschaften werden mit `|` kombiniert:

| Konstante | Bedeutung |
|---|---|
| `BLE_READ` | Central darf den Wert lesen |
| `BLE_WRITE` | Central darf den Wert schreiben |
| `BLE_NOTIFY` | Gerät darf Notifications an einen abonnierten Central pushen |

| Funktion | Beschreibung |
|---|---|
| `int bleServer(char name[])` | Server-Konfiguration beginnen; `name` ist der beworbene Gerätename. Aktiviert BLE zur Laufzeit. Liefert 1 |
| `int bleService(char uuid[])` | Die Service-UUID setzen (16- oder 128-Bit-String). Liefert 1 |
| `int bleChar(char uuid[], int props)` | Eine Charakteristik hinzufügen; `props` = `BLE_READ`/`BLE_WRITE`/`BLE_NOTIFY` (mit `|` kombiniert). Liefert ein **Handle** (≥ 0) für die Aufrufe unten, oder -1 |
| `int bleServerStart()` | Den Service aufbauen und das Werben starten. Liefert 1 |
| `int bleConnected()` | 1, wenn ein Central (Handy) verbunden ist, sonst 0 |
| `int bleCharWritten(int h)` | Anzahl der Bytes, die der Central seit dem letzten Lesen in Charakteristik `h` geschrieben hat (0 = nichts Neues) |
| `int bleCharRead(int h, char buf[])` | Diese geschriebenen Bytes in `buf` kopieren; löscht das Pending-Flag. Liefert die Länge |
| `int bleCharSet(int h, char buf[], int len)` | Den Wert setzen, den ein Central von `h` liest (ohne Notification). Liefert 1 |
| `int bleNotify(int h, char buf[], int len)` | Den Wert setzen **und** eine Notification an den abonnierten Central pushen. Liefert 1 |
| `int bleServerStop()` | Das Werben stoppen. Liefert 1 |

Den Server in `main()` aufbauen, dann in `TaskLoop()` mit `bleCharWritten()` / `bleCharRead()` auf
Handy→Gerät-Daten pollen und mit `bleNotify()` / `bleCharSet()` pushen. Das GATT-Layout wird **einmal
pro Boot** aufgebaut — um die Services/Charakteristiken zu ändern, das Gerät neu starten (ein erneuter
Skript-Lauf hängt sich an den bestehenden Server an). Funktioniert auf jedem ESP32 mit BLE: Auf dem
ESP32-P4 ist das Funkmodul der On-Board-C6 über esp-hosted, auf anderen ESP32 der native Controller —
die API ist identisch. Mit einer Handy-App wie **nRF Connect** testen.

Siehe `examples/ble_server.tc` für einen Server im Nordic-UART-Stil (Handy schreibt auf RX → schaltet
Power1; Gerät benachrichtigt einen hochzählenden Zähler auf TX).

```c
// GATT-Server: Handy schreibt 00/01 auf RX -> Power1; Gerät benachrichtigt einen Zähler auf TX.
#define RX "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define TX "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
int hrx; int htx; int n; char buf[64];

int main() {
  bleServer("TasmotaBLE");
  bleService("6e400001-b5a3-f393-e0a9-e50e24dcca9e");
  hrx = bleChar(RX, BLE_WRITE);
  htx = bleChar(TX, BLE_READ | BLE_NOTIFY);
  bleServerStart();
  n = 0;
  return 0;
}

void TaskLoop() {
  if (bleCharWritten(hrx)) {                 // Handy -> Gerät
    bleCharRead(hrx, buf);
    tasmCmd(buf[0] ? "Power1 1" : "Power1 0", buf);
  }
  if (bleConnected()) {                      // Gerät -> Handy
    n = n + 1; buf[0] = n & 0xff; buf[1] = (n >> 8) & 0xff;
    bleNotify(htx, buf, 2);
  }
  delay(1000);
}
```

### Bluetooth Classic — SPP (nur ursprünglicher ESP32, benötigt USE_TINYC_SPP)

> **Hinweis:** Bluetooth Classic braucht einen **ursprünglichen ESP32**. S3, C3, C5, C6 und P4
> können ausschließlich BLE, der S2 hat gar kein Bluetooth. Der neue ESP32-S31 hat ebenfalls ein
> Classic-Funkteil, dort wurde der Treiber aber erst in einem Testbau gestartet und noch nicht mit
> einem Gerät verbunden.

Eine **serielle Verbindung zu jedem Bluetooth-Classic-Gerät**. Das Protokoll darüber
steht im Skript, nicht in der Firmware — dasselbe Grundwerkzeug bedient SMA-Wechselrichter,
OBD-Adapter, Waagen und Bondrucker, und es lässt sich ohne Flashen ändern.

| Funktion | Beschreibung |
|----------|--------------|
| `int sppInit()` | Stapel hochfahren (mehrfach aufrufbar). `1` = bereit. Kostet ~48 KB internen Heap. |
| `int sppConnect("aa:bb:..", kanal)` | Als Master verbinden. `kanal 0` = über die Dienstsuche ermitteln. Adresse auch als `char[]`. `0` = angestoßen, `<0` = Fehler. Kehrt SOFORT zurück — `sppState()` abfragen. |
| `int sppState()` | `0` aus, `1` bereit, `2` verbindet, `3` **offen**, `4` letzter Versuch FEHLGESCHLAGEN |
| `int sppAvailable()` | wartende Bytes |
| `int sppRead(char buf[], int n)` | nicht blockierend; liefert, was da ist (auch 0) |
| `int sppWrite(char buf[], int n)` | senden; gesendete Bytes oder `-1` |
| `int sppClose()` | trennen (Stapel bleibt oben) |
| `int sppDeinit()` | Stapel **abbauen**, die ~48 KB zurückgeben |
| `int sppScan(char buf[], int n, int sekunden)` | Suche; schreibt je Fund `"AA:BB:CC:DD:EE:FF Name\n"`. Gibt die Anzahl zurück. Wartet die Suchzeit ab. |

**Lesen blockiert nicht.** `sppRead()` liefert, was angekommen ist, und kehrt sofort
zurück — das Skript wartet selbst und bleibt Herr des Ablaufs. Würde die Firmware warten,
hängte die VM an den Zeitüberschreitungen der Gegenstelle.

⚠️ **Aus `TaskLoop()` betreiben, NIE aus einem `spawnTask()`-Worker.** Ein Worker läuft auf
einer eigenen VM, deren Feld-Tabelle nie gefüllt wird — dort hat *jedes* `char[]` die
Größe 0 und der erste Zugriff endet in Laufzeitfehler 9.

⚠️ **`sppDeinit()` ist wichtig.** Der Stapel belegt ~48 KB, solange er läuft, und gibt sie
von selbst nie zurück; ein offener RFCOMM-Kanal kostet weitere ~19 KB. Auf einem 4-MB-Board
blieben damit 2,3 KB frei bei einem größten Block von 1,5 KB — und *jeder* Funktionsaufruf
der VM braucht 1 KB am Stück. Der Fehlschlag meldet sich als **"Stack overflow"**, weil die
OOM-Pfade des Laders diesen Code zurückgeben. Nichts daran zeigt auf Bluetooth.

⚠️ **Vor `sppInit()` den freien Speicher prüfen.** Bluedroids eigenes `bta_sys_init()` macht
ein memset auf einen *ungeprüften* malloc; bei Speichermangel schreibt es auf NULL und das
ganze Gerät startet neu (`Exception 29 StoreProhibited`). Mit `tasm_heap` / `tasm_maxblock`
absichern und lieber einen Takt auslassen.

**Fehlersuche.** Die Firmware protokolliert jedes SPP- und GAP-Ereignis mit Status. Die
Schichten antworten in dieser Reihenfolge, und wo das Protokoll aufhört, liegt der Fehler:

```
SPP: gap ACL_CONN_CMPL stat=0   Basisband steht -> Funk, Adresse und Reichweite stimmen
SPP: ev CL_INIT status=0        die RFCOMM-Anfrage ist raus
SPP: gap AUTH_CMPL stat=0       Kopplung erledigt (nur falls verlangt)
SPP: ev OPEN status=0           Kanal offen — erst jetzt meldet sppState() eine 3
```

Gar kein `ACL_CONN_CMPL` heißt: die Gegenstelle hat nicht geantwortet — zu weit weg, aus,
oder ihr einziger Verbindungsplatz ist belegt. GAP-Statuswerte über 0x100 sind HCI-Fehler
und werden zusätzlich im Klartext ausgegeben (`stat=260` = HCI 0x04 = PAGE TIMEOUT).

**Voraussetzungen.** Tasmota liefert ein mit NimBLE vorkompiliertes
Framework ohne jeden Classic-Header; die Umgebung muss es mit Bluedroid neu bauen und drei
`-I`-Pfade von Hand ergänzen. Einzelheiten im Kopf von
`tasmota/include/xdrv_124_tinyc_spp.h`.

Siehe `examples/spp_scan.tc` (findet die Suche überhaupt etwas?), `examples/spp_connect.tc`
(an welcher Schicht stirbt eine Verbindung?) und `examples/sma_sunnyboy.tc` (ein
vollständiges Protokoll darüber).

### USB-Host seriell — FTDI (nur ESP32-S3 / S2, benötigt USE_TINYC_USBSERIAL)

Hier ist der ESP32 der **Host**, nicht das Gerät: Ein USB-Seriell-Adapter an der OTG-Buchse
wird für das Skript zu einer seriellen Schnittstelle. Bei Geräten mit fest eingebautem FTDI,
deren UART nirgends herausgeführt ist (etwa einem VarioLab), ist das der einzige Zugang.
Unterstützt wird nur FT232R/FT232RL (`0403:6001`). FTDI ist herstellerspezifisch, kein CDC,
ein allgemeiner Klassentreiber erreicht den Chip also nicht.

| Funktion | Beschreibung |
|----------|-------------|
| `int usbInit()` | USB-Host starten (mehrfacher Aufruf schadet nicht). `1` = läuft, `0` = nicht möglich. Kostet etwa 20 KB Heap. Das Gerät darf vorher oder nachher angesteckt werden. |
| `int usbState()` | `0` aus, `1` Host bereit, `2` **FTDI erkannt**, `3` **offen**, `4` Fehler. Fällt auf `1` zurück, wenn das Gerät abgezogen wird. |
| `int usbOpen(baud)` | Chip zurücksetzen, 8N1 mit `baud` einstellen, Lesen starten. `1` = offen. Nur im Zustand `2` sinnvoll. |
| `int usbAvailable()` | Anzahl Bytes, die im Ringpuffer warten |
| `int usbRead(buf[], max)` | In ein int-Array lesen, **ein Byte je Element** (wie bei SPP). Gibt die Anzahl zurück, `0` = nichts da. |
| `int usbWrite(buf[], n)` | `n` Array-Elemente als Bytes senden. Gibt die gesendeten Bytes zurück, `-1` = Fehler. |
| `int usbClose()` | Lesen beenden, der Host läuft weiter |
| `int usbDeinit()` | Host beenden und den Speicher freigeben |
| `int usbInfo(sel)` | `0` = VID, `1` = PID, `2` = empfangene Bytes, `3` = gesendete Bytes, `4` = **verlorene** Bytes (Ringpuffer übergelaufen, das Skript liest zu langsam) |

**In `TaskLoop()` lesen, nicht in einem Callback.** Bei 230.400 Baud kommen 23 kB/s an. In
`Every50ms()` konkurriert das mit der Hauptschleife von Tasmota, und der Ringpuffer läuft
über. Zu sehen ist das an `usbInfo(4)`.

**Durchsatz, gemessen an einem echten VarioLab (12.09.2026):**

| | |
|---|---|
| Senden | **22.349 B/s = 97 % der Leitung**, 262.144 von 262.144 Bytes, 0 verloren |
| Empfangen | 18,5 kB/s dauerhaft, zweimal 15 s, 0 verloren. Mehr sendet dieses Gerät nicht. |

⚠️ **Der Host muss die 5 V (VBUS) liefern.** Wird der Zustand `2` nie erreicht, messen Sie das
zuerst. Ein Gerät ohne Strom meldet sich nicht an.

**Nur für Änderungen am Treiber wichtig:**

- `usb_host_lib_handle_events` mit Wartezeit `0` aufrufen. Eine blockierende Wartezeit hält
  auch die Übertragungen auf; mit 50 ms kamen nur 4,96 kB/s an.
- Der Ringpuffer hat 16 kB (0,7 s), damit er einen WLAN-Aussetzer übersteht. Mit 2048 Bytes
  gingen einzelne Bytes verloren.
- Die Eingangspuffer müssen 64 Bytes groß bleiben. Der FTDI stellt **jedem** 64-Byte-Paket zwei
  Statusbytes voran, der Treiber entfernt nur die ersten beiden je Puffer. Mehr Durchsatz
  bringen mehr gleichzeitige Übertragungen (`TC_USB_IN_N`, derzeit 4).

**Beispiel: eine TCP-Brücke (`examples/usb_variolab_tcp.tc`).** Ein PC-Programm öffnet
`<esp-ip>:2000` und spricht mit dem Gerät, als wäre die serielle Schnittstelle lokal.

```c
int b[1024];          // 1024, not 256: 90 round trips per second, not 360
int offen = 0;

int main() {
    usbInit();
    tcpServer(2000);
    return 0;
}

void TaskLoop() {
    if (usbState() == 2 && offen == 0) {
        if (usbOpen(230400) == 1) { offen = 1; }
    }
    if (usbState() < 2) { offen = 0; }

    int n = tcpAvailable();
    if (n > 0) {
        n = tcpReadArray(b);
        if (n > 0 && offen == 1) { usbWrite(b, n); }
    }
    if (offen == 1 && usbAvailable() > 0) {
        n = usbRead(b, 1024);
        if (n > 0) { tcpWriteArray(b, n, 0); }   // 0 = raw bytes; 1 would be uint16!
    }
    delay(2);
}
```

### LVGL-GUI (ESP32 — benötigt USE_TINYC_LVGL)

Baue eine **retained-mode, berührungsfähige GUI** auf dem Display des Geräts mit der LVGL-9-Engine
(Buttons, Slider, Diagramme, …). Aufgesetzt auf Tasmotas `xdrv_54_lvgl` über Universal Display —
zeichnet also auf dasselbe Panel wie `drawLine()`/TinyUI und nutzt denselben Touch-Treiber (GT911
usw.). **Benötigt eine Firmware mit `USE_TINYC_LVGL`** (zieht `USE_LVGL` mit, ≈ **+250 KB Flash** +
ein partieller Zeichenpuffer in RAM/PSRAM). Ohne diesen Build ist jeder `lvgl*`-Builtin ein No-op und
liefert `0`. Nur ESP32-Familie.

LVGL ist *nicht* reentrant: Die Firmware rendert es im Haupt-Loop, während deine `lvgl*`-Aufrufe auf
dem VM-Task laufen — ein Mutex serialisiert das automatisch, du rufst die Builtins einfach normal auf.

**Rotation.** `DisplayRotate 0|1|2|3` (0/90/180/270°) dreht das gesamte Panel — Legacy-`dsp*`-Zeichnen,
LVGL **und** Touch folgen alle — auf dem P4-MIPI-DSI-Panel; der Renderer transponiert in den
Portrait-Framebuffer, kein Code pro App nötig. Für eine **Querformat**-LVGL-UI `DisplayRotate 1`
**persistent setzen und neu starten**, damit das Panel gedreht hochkommt, *bevor* `lvglInit()` den
Screen in der getauschten Auflösung anlegt. (Ein Wechsel zur Laufzeit unter einem laufenden
LVGL-Screen kann das gerade gerenderte Frame stören.)

**Modell.** Objekte werden über einen Integer-**Handle** (1…) angesprochen. **Handle `0` ist der
aktive Screen** — als Parent (`lvglLabel(0)`) oder zum Stylen des Screens selbst
(`lvglSetBgColor(0, …)`). Handles werden automatisch ungültig entfernt, wenn LVGL ein Objekt löscht
(keine baumelnden Handles). Es gibt **keinen Callback nach TinyC**; stattdessen **pollst** du einen
Event-Ring in deiner Schleife (wie bei BLE):
`while (lvglEvent()) { if (lvglEventObj()==btn && lvglEventCode()==10) … }`.

Farben sind `0xRRGGBB`. Häufige LVGL-9-Konstanten als einfache Integer:
- **Align:** `1`=TOP_LEFT, `2`=TOP_MID, `5`=BOTTOM_MID, `9`=CENTER.
- **Event-Codes:** `0`=ALL, `1`=PRESSED, `4`=SHORT_CLICKED, `10`=CLICKED, `11`=RELEASED, `35`=VALUE_CHANGED.
- **Style-Props (`lvglSetStyleInt`):** `120`=RADIUS, `56`=BORDER_WIDTH, `112`=OPA.
- **Chart:** Typ `1`=LINE, `2`=BAR; Achse `0`=PRIMARY_Y.

**Lebenszyklus & Objekte**

| Funktion | Beschreibung |
|---|---|
| `int lvglInit()` | LVGL auf dem Panel starten (idempotent). 1 = aktiv. Einmal vor allen anderen `lvgl*` aufrufen. |
| `int lvglActive()` | 1 wenn LVGL läuft, sonst 0 |
| `int lvglObj(int parent)` | Basis-Container. `parent` = Handle oder 0 (Screen). Liefert Handle (0 = Tabelle voll) |
| `int lvglLabel(int parent)` | Label erzeugen |
| `int lvglButton(int parent)` | Button erzeugen (Beschriftung als Kind-Label hinzufügen) |
| `int lvglDelete(int h)` | Objekt (samt Kindern) löschen. 1=ok |
| `int lvglClean(int h)` | Nur die Kinder eines Objekts löschen |

**Allgemeine Eigenschaften**

| Funktion | Beschreibung |
|---|---|
| `void lvglSetPos(int h, int x, int y)` | Absolute Position im Parent |
| `void lvglSetSize(int h, int w, int ht)` | Größe in Pixeln |
| `void lvglAlign(int h, int align, int dx, int dy)` | Ausrichtung im Parent (z. B. `9`=CENTER) + Offset |
| `void lvglSetText(int h, str)` | Label-/Checkbox-Text setzen |
| `void lvglSetBgColor(int h, int rgb888)` | Hintergrundfarbe (deckend) |
| `void lvglSetTextColor(int h, int rgb888)` | Textfarbe |
| `void lvglSetStyleInt(int h, int prop, int val)` | Generischer Int-Style auf MAIN (z. B. `120`=RADIUS) |

**Events (Polling)**

| Funktion | Beschreibung |
|---|---|
| `void lvglEventEnable(int h, int filter)` | Events mit Code `filter` (0=ALL) von Objekt `h` in den Ring leiten |
| `int lvglEvent()` | Nächstes Event in „current" holen; 1=erhalten, 0=leer |
| `int lvglEventObj()` | Handle des aktuellen Events |
| `int lvglEventCode()` | Code des aktuellen Events (z. B. `10`=CLICKED, `35`=VALUE_CHANGED) |

**Wert-Widgets**

| Funktion | Beschreibung |
|---|---|
| `int lvglSlider(int parent)` / `lvglBar` / `lvglArc` | Slider / Bar / Arc erzeugen |
| `int lvglSwitch(int parent)` / `lvglCheckbox(int parent)` | Switch / Checkbox erzeugen |
| `void lvglSetValue(int h, int v, int anim)` | Wert setzen (Slider/Bar/Arc). `anim`=1 animiert (Arc ignoriert es) |
| `int lvglScreenCreate()` | Einen neuen, leeren **Bildschirm** anlegen (ein Wurzelobjekt ohne Elternteil) und dessen Handle liefern. Darauf eine zweite Seite der Oberfläche aufbauen und mit `lvglScreenLoad` umschalten. |
| `void lvglScreenLoad(int h)` | Bildschirm `h` sofort zum aktiven Bildschirm machen. |
| `void lvglScreenLoadAnim(int h, int anim, int ms)` | Zu Bildschirm `h` mit einem Übergang von `ms` Millisekunden wechseln. `anim`: `0`=keiner, `1`-`4`=über links/rechts/oben/unten, `5`-`8`=schieben links/rechts/oben/unten, `9`=einblenden, `10`=ausblenden, `11`-`14`=hinaus links/rechts/oben/unten. |
| `int lvglGetValue(int h)` | Aktueller Wert (Slider/Bar/Arc) |
| `void lvglSetRange(int h, int min, int max)` | Wertebereich |
| `void lvglSetChecked(int h, int on)` | Checked-Zustand setzen (Switch/Checkbox) |
| `int lvglIsChecked(int h)` | 1 wenn checked |
| `void lvglArcBgAngles(int h, int start, int end)` | Den **Hintergrund-Bogen** eines Arc in Grad festlegen (LVGL: 0°=rechts, 90°=unten, 180°=links, 270°=oben). `135,45` = eine 270°-Skala; `180,360` = ein oberer Halbkreis. |
| `void lvglArcStyle(int h, int part, int rgb, int width)` | Farbe und Dicke eines Arc-**Teils**: `0`=MAIN (Hintergrundbahn), `1`=INDICATOR (Wertbogen), `2`=KNOB. Ermöglicht zonierte Skalen und farbige Wertbogen (das allgemeine `lvglSetBgColor`/`lvglSetStyleInt` erreicht nur MAIN). `width<=0` behält die aktuelle Dicke des Teils. |
| `void lvglLinePoly(int h, int xs[], int ys[], int n)` | Einen kompletten **Streckenzug aus N Punkten** mit einem einzigen `lvglLine`-Objekt zeichnen — parallele int-Arrays `xs`/`ys` übergeben (absolute Bildschirmpixel). Deutlich günstiger als N Zweipunkt-Segmente und mit sauberen Verbindungen; geeignet für eine Diagrammkurve, ein Gitterlinien-Büschel oder ein Bogenband einer Skala (den Bogen in `xs`/`ys` abtasten). Die Arrays werden kopiert, ein gemeinsamer Zwischenpuffer ist also unbedenklich. |
| `void lvglRotate(int h, int deci_deg)` | **Jedes** Objekt per LVGL-Transformation um seinen Mittelpunkt drehen, in 0,1°-Schritten (`2700` = 270°). Für einen senkrechten y-Achsen-Titel (ein gedrehtes `lvglLabel`). Wird auf dem partiell zeichnenden DSI dargestellt. |

**Diagramm & Bild**

| Funktion | Beschreibung |
|---|---|
| `int lvglChart(int parent)` | Diagramm erzeugen |
| `void lvglChartType(int h, int type)` | `1`=LINE, `2`=BAR |
| `int lvglChartSeries(int chart, int rgb888)` | Farbige Serie hinzufügen; liefert Serien-Handle |
| `void lvglChartNext(int chart, int series, int v)` | Nächsten Wert einschieben (scrollend) |
| `void lvglChartRange(int chart, int axis, int min, int max)` | Y-Achsen-Bereich (`axis` 0=PRIMARY_Y) |
| `void lvglChartCount(int chart, int n)` | Anzahl der Punkte |
| `void lvglChartUpdateMode(int chart, int mode)` | `0` = schieben (LVGL-Vorgabe), `1` = umlaufend. **Entscheidet, ob eine schnelle Messkurve überhaupt darstellbar ist** — siehe Hinweis unten. |

> **⭐ Schnelle Messkurven: der Modus zählt, nicht nur die Rate.**
> Beim **Schieben** wandern bei jedem neuen Wert *alle* Punkte, also wird die **ganze
> Diagrammfläche** ungültig und neu gezeichnet. **Umlaufend** überschreibt den ältesten
> Wert an Ort und Stelle — ein wandernder Schreibstrich wie auf einem Krankenhausmonitor —
> und nur eine schmale Spalte wird ungültig. Bei einer 760x300-Fläche mit 250 Punkten sind
> das rund 228.000 Pixel je Wert gegen etwa 900, also Faktor ~250. Bei 250 Hz (EKG) ist
> Schieben aussichtslos und Umlaufen unproblematisch. LVGL steht auf Schieben, der Aufruf
> ist also nötig.
>
> Wer beim Schieben bleibt, entkoppelt stattdessen die Raten: mit voller Geschwindigkeit in
> einen Ringpuffer abtasten und je Bild 8-10 Punkte anhängen, 25-30 Bilder/s. Mehr sieht
> das Auge ohnehin nicht.
| `int lvglImage(int parent)` | Bild erzeugen |
| `void lvglImageSrc(int h, str path)` | Bildquelle aus LVGL-FS-Pfad (z. B. `"A:/logo.bin"` oder `"A:/img.png"` — PNG-Dekodierung ist eingebaut) |
| `void lvglImageAngle(int h, int deci_deg)` | Bild drehen, 0,1°-Einheiten (3600 = 360°) — z. B. ein Uhrzeiger |
| `void lvglImagePivot(int h, int x, int y)` | Drehpunkt setzen, px ab Bild-Ecke oben links (Standard = Bildmitte) |
| `void lvglSetFont(int h, int size)` | Schriftgröße eines Labels setzen; auf die eingebauten Montserrat-Größen (10/14/20/28) gerundet. |
| `void lvglImageScale(int h, int sx, int sy)` | Bild pro Achse skalieren, 256 = 100% (z. B. ein pulsierendes Cover). |
| `int lvglCanvas(int parent)` | Ein Live-Bild-Objekt mit rohem RGB565-Puffer erzeugen. Trotz des Namens ist es ein `lv_image`, also wirken `lvglImageScale`/`lvglImageAngle`/`lvglImagePivot` darauf — für Kamera-Frames oder jeden dynamischen Pixelpuffer. |
| `void lvglCanvasSetImgSlot(int canvas, int img_slot)` | Ein `lvglCanvas` ohne Kopie auf einen PSRAM-RGB565-**Bild-Slot** (0-3, z. B. aus `dspLoadImageFromCam`) zeigen lassen und neu zeichnen. Der Slot muss bis zum nächsten Aufruf gültig bleiben; den Slot des Vorframes mit `dspFreeImage` freigeben. So wird ein Live-Kamerabild auf dem LVGL-Screen getrieben (siehe `examples/cam_view_lvgl.tc`). |
| `int lvglLine(int parent)` | Ein Linien-Objekt erstellen. |
| `void lvglLinePoints(int h, int x1, int y1, int x2, int y2)` | Die zwei Endpunkte einer Linie setzen. |
| `void lvglLineStyle(int h, int rgb, int width)` | Farbe (0xRRGGBB) und Breite (px) einer Linie setzen. |

Beispiele: `lvgl_demo.tc` (Button → Label), `lvgl_widgets.tc` (Slider/Bar/Switch), `lvgl_chart.tc`
(Live-Diagramm), `lvgl_smoke.tc` (Bring-up-Test).

### Debug

| Funktion      | Beschreibung                    |
|---------------|---------------------------------|
| `dumpVM()`    | VM-Zustand auf Konsole ausgeben |
| `int vmStackDepth()` | Liefert die aktuelle Tiefe des Operanden-Stacks. Diagnose für Stack-Lecks in Skripten/Callback-Ketten — an gleicher Stelle über mehrere Durchläufe aufrufen; der Wert sollte konstant bleiben. |

---

## Multi-VM Slots (ESP32)

Auf dem ESP32 können bis zu **6 unabhängige TinyC-Programme** gleichzeitig in separaten VM-Slots laufen. Jeder Slot hat eigenen Bytecode, Globals, Stack, Heap und Ausgabepuffer. Speicher wird dynamisch allokiert — leere Slots kosten null Bytes, nicht-autoexec Slots verwenden Lazy Loading (nur ~33 Bytes bis zum ersten Start). Der ESP8266 unterstützt nur 1 Slot.

### Slot-Konfiguration

Slot-Zuweisungen und Autoexec-Flags werden in `/tinyc.cfg` auf dem Dateisystem gespeichert. Diese Datei wird automatisch erstellt und aktualisiert, wenn ein Programm geladen, hochgeladen oder das Autoexec-Flag umgeschaltet wird. Eine manuelle Bearbeitung ist nicht notwendig.

Beispiel `/tinyc.cfg`:
```
/weather.tcb,1
/display.tcb,1
/logger.tcb,0
,0
_info,0
```

Jede Zeile entspricht einem Slot (0–3): `Dateiname,Autoexec-Flag`. Die letzte Zeile `_info,<0|1>` steuert, ob Debug-Statuszeilen auf der Tasmota-Hauptseite angezeigt werden.

### Tasmota-Befehle

Alle Befehle verwenden standardmäßig Slot 0, wenn keine Slot-Nummer angegeben wird (abwärtskompatibel).

| Befehl                        | Beschreibung                                     |
|-------------------------------|--------------------------------------------------|
| `TinyC`                       | Status aller Slots anzeigen (JSON). Je Slot ist `Size` das Programm in Bytes und `Ram` der RAM, den der Slot belegt (Slot-Struktur, RAM-Kopie des Programms, Stack, Globals, Konstanten, Heap; ein Programm, das aus dem Plugin-Flash läuft, braucht keine Kopie; Frame-Caches zählen nicht mit). `Ram` steht auch in der Telemetrie (`TinyC`, `TinyC<n>`) und in der Statuszeile der Hauptseite |
| `TinyCRun [slot] [/datei.tcb]`| Slot starten (optional Datei vorher laden)       |
| `TinyCStop [slot]`            | Slot stoppen                                     |
| `TinyCReset [slot]`           | Slot stoppen und zurücksetzen                   |
| `TinyCExec <n>`               | Instruktionen pro Tick setzen (Standard 1000)    |
| `TinyCInfo 0\|1`              | VM-Debug-Zeilen auf Hauptseite ein-/ausblenden   |
| `TinyCUdp [0\|1]`              | UDP-Globals prüfen (`1`/`0` schaltet den Empfang auf den alten NetworkUDP-Weg bzw. den eigenen lwIP-Socket, zum Vergleichen): je angemeldetem Namen letzter Wert, empfangene Pakete (`rx`) und davon an eine VM verteilte (`inj`) im Log; Antwort mit Summen (`Rx`, `Unknown`, `SlotSkip`, `Raw`/`Pkts` vor/nach Doppelten, Gruppenbeitritt je Netzschnittstelle). Kommt ein Wert nicht an, zeigt `rx 0`, ob das Paket gar nicht empfangen wurde. |
| `TinyCStrict [0\|1]`           | `1` = ein String, der gekürzt werden müsste (`strcpy`/`strcat` in ein zu kleines Array, fester Puffer in einem Syscall), hält das Skript mit "String truncated" an; die Logzeile `TCC: HALT (TinyCStrict)` nennt Skript, Syscall, Längen und den Anfang des Strings. `0` (Standard) = der String wird gekürzt und dieselbe Zeile einmal je Skriptladung geloggt. Wird nicht gespeichert - ein Neustart schaltet ab; Bauvorgabe `-DTINYC_STRICT=1`. Für die Entwicklung gedacht. |
| `TinyCLogName [0\|1]`          | `1` = jede Zeile, die ein Skript mit `addLog()` / `addLogLvl()` schreibt, beginnt mit dem `// @name:` des Programms in eckigen Klammern, `TCC: [Name] Text`; so sieht man in der Konsole, welches Skript sie geschrieben hat (ein Skript ohne `@name` bleibt unverändert; trägt es selbst ein Präfix, stehen beide da). `0` (Standard) = unverändert. Wird in `/tinyc.cfg` gespeichert (`_logname,1`); Bau-Standard `-DTINYC_LOG_NAME=1`. |
| `TinyCTlsCert <Zertifikatsdatei> <Schluesseldatei>` / `0` | ESP32: ein TLS-**Client-Zertifikat** laden, das `tlsConnect()` zeigt, wenn der Server danach fragt (Smart-Meter-Gateways mit Anmeldung per Zertifikat). Zertifikatsdatei: das X.509-Zertifikat (DER) als Hex-Text; Schlüsseldatei: Zeile 1 `P-256` oder `P-384`, Zeile 2 der private EC-Skalar als Hex, optional Zeile 3 `RSA`, wenn eine RSA-CA es signiert hat. Beide Dateien dürfen `*.secret` sein (die Firmware liest sie selbst, die Antwort enthält nie Schlüsselmaterial). `0` = aus, ohne Argument = Zustand. **Wirkt nur in einem Bau mit `USE_MQTT_CLIENT_CERT`** (rund +12 KB Code; die EEBUS-Bauten haben es, die Standard-TinyC-Images nicht). Ohne den Schalter lädt der Befehl nichts und antwortet `{"loaded":0,"error":"needs USE_MQTT_CLIENT_CERT"}`. Andreas, 08.11.2026 |
| `TinyCTlsGueltig` | ESP32: das ERSTE Zertifikat, das die Gegenstelle beim LETZTEN TLS-Verbindungsaufbau ohne Prüfung geschickt hat (`tlsConnect()` / `setInsecure`), z. B. das selbstsignierte TLS-Zertifikat eines Smart-Meter-Gateways: `{"host","von","bis" (UTC),"zeit":"UTC","fuer" (Subject-CN, nur die letzten 4 Zeichen, der Rest `*`),"seriennr","seriennr_hex"}`. Bei einem Gateway ist `bis` das Datum, bis zu dem es getauscht werden muss (TRuDI zeigt es als "Zertifikat der TLS-Verbindung"). Vor der ersten Verbindung leer; die nächste Verbindung überschreibt es. |
| `TinyCIde [url]`              | Browser-IDE aus dem Repo (oder einer URL) aktualisieren; ersetzt `/tinyc_ide.html.gz`, kein Dateimanager (benötigt `USE_UFILESYS`) |

> ⚠️ **Ein Firmware-Flash tauscht die IDE NICHT mit aus.** Die Browser-IDE ist eine *Datei im Geräte-Dateisystem* (`/tinyc_ide.html.gz`) und nicht Teil des Firmware-Abbilds. Nach dem Flashen einer Version mit neuen Syscalls kennt die alte IDE diese nicht, und der Compiler meldet `Undefined function: <name>` — obwohl die Firmware es könnte. Nach jedem Firmware-Update, das neue Built-ins bringt, einmal **`TinyCIde`** in der Konsole aufrufen und die Browser-Seite hart neu laden.
| `TinyC ?<abfrage>`            | Globale Variablen per Index abfragen (siehe unten)|
| `TinyCChkpt`                  | Partitionstabelle anzeigen (nur ESP32). Es listet nur und packt (`p`); die Plugin-Partition `custom` legt der Treiber-Befehl **`chkpt a<n>`** an (z. B. `chkpt a2` = 128 KB), nicht `TinyCChkpt` |
| `TinyCFlash [0\|1]`          | ESP32 mit Plugin-Partition (`custom`): wohin ein hochgeladenes `.tcb` geht. `0` (Vorgabe) = Dateisystem wie bisher. `1` = Plugin-Flash als Modultyp `xtcb`; der Lader führt es dann direkt aus dem Flash aus (keine RAM-Kopie, spart die Programmgröße im Heap; C3 etwa 5 % langsamer, S3 gleich). Gilt für `/tc_upload` (IDE, `tc_deploy`, curl) und die `/tc`-Seite; `/tc_upload?flash=0\|1` überstimmt es je Upload. Der Modulname ist der Dateiname ohne `.tcb`; der Kopf fasst 15 Zeichen, ein längerer Name wird zu den ersten 10 Zeichen + `~` + 4 Hexziffern des CRC32 des ganzen Namens (`tcb2plug.py` macht dasselbe). Der Lader sucht immer zuerst im Plugin-Flash und bevorzugt eine abweichende Datei im Dateisystem (Größe/CRC32). Gespeichert in `/tinyc.cfg` als `_toflash,1`. Die Partition entsteht jederzeit mit `chkpt a<n>` (n x 64 KB, höchstens 8) und verschwindet mit `chkpt r` (formatiert das Flash-Dateisystem) |
| `TinyCToFlash [slot]` / `TinyCToFs [slot]` | Programm eines Slots zwischen Dateisystem und Plugin-Flash (`xtcb`) verschieben, direkt auf dem Gerät: `ToFlash` schreibt die Datei (oder die RAM-Kopie des Slots) als `xtcb` und löscht die Datei, `ToFs` schreibt die Datei zurück und entfernt das Modul. Der Slot wird vom neuen Ort geladen und wieder gestartet, wenn er gestartet war (auch ein Programm, dessen `main()` zurückgekehrt ist und das nur auf Callbacks, Webseiten und Befehle antwortet). Antwort `Done` oder der Grund (`no room in plugin flash`, `bad file name`, ...). Die Slot-Zeilen auf `/tc` haben dasselbe als Knopf. |
| `TinyCHeap`                   | Fragmentierung des INTERNEN Heaps (ESP32): frei, größter Block, Zahl der Blöcke und Löcher und ein Größenhistogramm beider (`heap_caps_walk`), dazu PSRAM. Der freie Heap allein verbirgt Fragmentierung; ein kleiner `largest` mit vielen kleinen `holes` ist die Krankheit |
| `TinyCPsram [grenze]`         | ESP32 mit PSRAM: ab welcher Bytezahl `malloc()` ins PSRAM geht. Jeder PSRAM-Bau startet mit **512** (`TC_PSRAM_DEFAULT`; die Framework-Vorgabe 4096 lässt alles Kleinere im internen DRAM landen und zerstückelt ihn). In `/tinyc.cfg` nur abgelegt, wenn es von der Bauvorgabe abweicht, beim Booten angewandt, bevor ein Slot lädt; `0` = Framework-Vorgabe 4096. DMA-Puffer und Task-Stapel bleiben ohnehin intern |

**Beispiele:**
```
TinyCRun                    → Slot 0 starten
TinyCRun /weather.tcb       → Datei in Slot 0 laden und starten
TinyCRun 2 /logger.tcb      → Datei in Slot 2 laden und starten
TinyCStop 1                 → Slot 1 stoppen
TinyCReset 3                → Slot 3 zuruecksetzen
TinyCInfo 1                 → Debug-Info auf Hauptseite anzeigen
```

### Web-Konsole (`/tc`)

Die TinyC-Konsolenseite unter `/tc` zeigt eine kompakte Übersicht aller Slots:

- **Statusanzeige**: grüner Punkt = aktiv (läuft oder Callback-bereit), orange = geladen aber nicht gestartet, grau = leer
- **Run / Stop Buttons**: kontextabhängig — Run ausgegraut wenn aktiv, Stop ausgegraut wenn inaktiv
- **A-Button**: schaltet Auto-Ausführung beim Booten um (grün = aktiviert). Wird sofort in `/tinyc.cfg` gespeichert
- **Programm laden**: Dateiauswahl mit Slot-Dropdown um beliebige `.tcb`-Datei in beliebigen Slot zu laden
- **Repository**: wenn `/tinyc_repo.cfg` auf dem Dateisystem existiert, wird ein entferntes Programm-Repository angezeigt (siehe unten)
- **Programm hochladen**: Datei-Upload mit Slot-Dropdown um eine `.tcb`-Datei direkt hochzuladen. Das kleine Textfeld neben dem Slot ist der Ordner auf dem Gerät (z. B. `/module`); leer = Hauptordner

### Programm-Repository

TinyC unterstützt das Herunterladen vorkompilierter `.tcb`-Programme aus einem entfernten Repository direkt auf dem Gerät.

**Einrichtung:**
1. Erstelle eine Datei `/tinyc_repo.cfg` auf dem Geräte-Dateisystem mit der Basis-URL des Repositories (eine Zeile):
   ```
   https://raw.githubusercontent.com/gemu2015/Sonoff-Tasmota/universal/tasmota/tinyc/bytecode
   ```
2. Das Repository muss eine `index.txt`-Datei enthalten, die die verfügbaren `.tcb`-Dateien auflistet (ein Dateiname pro Zeile):
   ```
   blink.tcb
   bme280.tcb
   lcd_i2c.tcb
   onewire.tcb
   ```
3. Die `.tcb`-Dateien müssen unter `<basis_url>/<dateiname>` erreichbar sein

**Verwendung:**
Wenn `/tinyc_repo.cfg` vorhanden ist, zeigt die TinyC-Konsolenseite ein zusätzliches **Repository**-Feld mit:
- Einem Dropdown mit allen `.tcb`-Dateien aus der entfernten `index.txt`
- Einem Slot-Wähler
- Einem **Download & Load**-Button, der die ausgewählte Datei auf das Geräte-Dateisystem herunterlädt und in den gewählten Slot lädt

Das Standard-Repository unter `https://raw.githubusercontent.com/gemu2015/Sonoff-Tasmota/universal/tasmota/tinyc/bytecode` enthält Beispielprogramme für Sensoren, Displays, Charts und mehr. Lade die mitgelieferte `tinyc_repo.cfg` auf dein Gerät hoch um es zu aktivieren.

#### Zwischen mehreren Repositories wählen

Ein Image kann mehrere Quellen anbieten. Die Liste ist **einkompiliert**, ein
frisch geflashtes Gerät hat sie also schon und es muss nichts hochgeladen
werden. Seit 1.6.74 hat der Standard unser Repository **und** das von ottelo
(`TINYC_REPO_LIST` in `xdrv_124_tinyc.ino`; seine Images tragen dieselben zwei
Einträge, ein Wechsel zwischen den Images behält also die Auswahl). Ein Bau kann
sie überschreiben:

```c
// user_config_override.h — ein Eintrag je Zeile, "Klarname|Basis-URL"
#define TINYC_REPO_LIST \
  "TinyC Examples (gemu2015)|https://raw.githubusercontent.com/gemu2015/Sonoff-Tasmota/universal/tasmota/tinyc\n" \
  "SmartMeter/PV/Emulator (ottelo)|https://raw.githubusercontent.com/ottelo9/tasmota-sml-script/main/tinyc"
```

Mit **einem** Eintrag zeigt die Seite gar kein Quellen-Klappmenü. Bis 1.6.73 war das
der Standard, und ein Gerät, das von Ottelos Image kam, verlor beim Update das
Klappmenü (und seine Programme); eine Datei `/tinyc_repos.cfg` mit den zwei Zeilen
oben bringt es ohne Flashen zurück.

Liegt `/tinyc_repos.cfg` auf dem Dateisystem, **ersetzt** sie diese Liste --
so lässt sich ein Gerät auch nach dem Flashen umstellen. Die `/tc`-Seite
zeigt dann ein zweites Klappmenü über der Programmliste; die Wahl merkt sich
der Browser.

**⚠️ Je Eintrag eine BASIS-URL, keine Bytecode-URL.** Alles, was ein
Repository liefert, hängt unter derselben Basis und wird daraus abgeleitet:

| abgeleiteter Pfad | wofür |
|---|---|
| `<basis>/bytecode` | `.tcb` + `index.json` (Programmliste) |
| `<basis>/examples` | `.tc` (Beispiele in der IDE) |
| `<basis>/tinyc_ide.html.gz` | IDE-Selbstupdate („Update IDE") |
| `<basis>` | die Seite `/tcrepo` |

Das ist Absicht: Umschalten schaltet **alles zusammen** um, damit niemand die
Beispiele des einen Forks gegen den Bytecode eines anderen laufen lässt.

**⚠️ `/tinyc_repo.cfg` (Einzahl) ist eine ANDERE Datei** und behält ihre alte
Bedeutung -- eine einzelne Bytecode-URL, kein Auswahlmenü. Sie enthält
`<basis>/bytecode`, die Liste enthält `<basis>`; genau deshalb sind es nicht
dieselben Dateien. Ein Gerät mit der alten Datei verhält sich unverändert.

**⚠️ Die Firmware auf dem Gerät wird NICHT mitgeschaltet.** Eine `.tcb` für
einen anderen Opcode-Satz stürzt nicht ab -- sie rechnet falsch. Die
Versionsmarke, die das abfängt, gehört in die `index.json` des Repositories.

### Klarnamen, Info-Links und Versionen (`// @name:` / `// @info:` / `// @version:`)

Beide Programmlisten auf der `/tc`-Seite zeigen nackte Dateinamen, solange ein
Programm nichts anderes sagt. Zwei Kommentarzeilen am Anfang der `.tc` ändern
das:

```c
// @name: SML Chart + Marstek CT002
// @info: https://ottelo9.github.io/tasmota-sml-script/ct002/
// @version: 20261017_1430
```

Der Compiler legt sie in den `.tcb`-Kopf, und die Seite zeigt dann
`SML Chart + Marstek CT002` (nur der Name, dazu das Versionsdatum aus der `"version"` des Repositorys, wenn es eine gibt: `SML Chart · 14.10.26`; der Dateiname steht als Tooltip der Slot-Zeile) samt einem
**i**-Knopf neben der Liste, der den Link öffnet. Der Knopf folgt der Auswahl und blendet ab,
wenn das gewählte Programm keinen Link trägt.

`@version` ist optional: `YYYYMMDD_HHMM`, Datum **und** Uhrzeit, von Hand gesetzt, wenn sich das Programm
ändert (nicht die Bauzeit, sonst würde jeder Neubau jedes Programm als geändert melden). Die Slot-Zeile
zeigt sie hinter dem Namen als `17.10.26 14:30`. Führt der `index.json` des Repositorys dieselbe Datei mit
einer **neueren** `"version"`, bekommt die Zeile einen `🔄`-Knopf, der nachfragt und dann
„Download & Load" in denselben Slot macht (die Einstellungen bleiben, die `.pvs` ist namensbasiert).
„Neuer" ist ein reiner Textvergleich, ein Testbau, der neuer ist als das Repository, bekommt also nie ein
Downgrade angeboten; steht eine der beiden Versionen nicht in dieser Form da (oder hat der Slot keine),
heißt es „anders". Keine `"version"` im Repository: kein Knopf. `compile_examples.mjs` schreibt `"version"`
in den `index.json` für Programme mit der Zeile.

Alles daran ist optional. Ein Programm ohne diese Zeilen steht genau so in der
Liste wie bisher, und `build.html` schreibt `index.json` **neben** `index.txt`
-- die Repository-Box liest die JSON und fällt auf die Textdatei zurück.
Alte Firmware gegen ein neues Repository und neue Firmware gegen ein altes
Repository laufen damit beide weiter.

`index.json`:

```json
{"programs":[{"file":"blink.tcb","name":"Blink"},
             {"file":"sml_chart_ct002.tcb","name":"SML Chart + Marstek CT002",
              "info":"https://ottelo9.github.io/tasmota-sml-script/ct002/"}]}
```

Zwei optionale Merkmale für ein Repository mit EIGENER Reihenfolge (ottelo, 12.10.2026): `"ordered":true`
auf oberster Ebene behält die Reihenfolge von `programs` bei, statt die Liste nach ihrem Etikett zu
sortieren, und ein Eintrag `{"sep":1}` wird zu einer gesperrten Trennzeile. Ohne `"ordered"` wird wie
bisher sortiert, Trennzeilen fallen dann weg.

```json
{"ordered":true,"programs":[{"file":"sml_simple.tcb","name":"SML Simple"},{"sep":1},
                            {"file":"sml_chart.tcb","name":"SML Chart"}]}
```

Anmerkungen:
- ⚠️ Die zwei Zeilen gehören an den **Anfang der Programmdatei, VOR die
  `#include`s**, und gelesen werden müssen sie aus der UNAUFGELOESTEN Quelle.
  Bausteine in `examples/common/` tragen eigene Kopfkommentare; sind die
  Includes erst eingesetzt, kann ein fremdes `// @name:` mitten in der Datei
  stehen und gewinnen. Der Compiler nimmt den ERSTEN Treffer, und `build.html`
  umgeht die Frage, indem es den Wert über `options.meta` aus der Datei
  mitgibt, die es vor dem Auflösen gelesen hat. (Von Hans gemeldet,
  2026-08-28, nachdem es sie gebissen hat.)
- Der Name ist auf 48 Byte begrenzt, die URL auf 160, beide auf Zeichengrenze
  gekürzt -- ein halb abgeschnittener Umlaut würde sonst die Anzeige
  zerlegen.
- Angeboten werden nur `http://`- und `https://`-Links. Ein `javascript:` in
  einer `.tcb`, die jemand anderes übersetzt hat, liefe sonst in der Herkunft
  des Geräts.
- Diese Felder ändern den Bytecode **nicht**. Der V6-Kopf ist
  selbstbeschreibend (`header_size` in B20-21), eine Firmware, die davon nichts
  weiß, überliest sie -- kein ABI-Schritt, jedes Gerät im Feld lädt so eine
  `.tcb`. Alles hinter dem Kopf ist bytegleich mit einem Bau ohne Annotation.

### API-Endpunkte

Die JSON-API unter `/tc_api` unterstützt einen `slot`-Parameter:

```
GET /tc_api?cmd=run&slot=2     → Slot 2 starten
GET /tc_api?cmd=stop&slot=1    → Slot 1 stoppen
GET /tc_api?cmd=status         → Status aller Slots
POST /tc_upload?slot=3&api=1   → .tcb in Slot 3 hochladen (JSON-Antwort)
POST /tc_upload?slot=3&api=1&dir=/module   → dasselbe, abgelegt als /module/<name>.tcb (Ordner wird angelegt; .pvs folgt)
```

**Upload-Ordner (`dir`).** `dir=/module` legt das Programm als `/module/<name>.tcb` ab und die Persist-Datei daneben; der Ordner wird bei Bedarf angelegt (mehrere Ebenen möglich). Ohne `dir` geht das Programm wie immer in den Hauptordner. Erlaubt ist nur ein einfacher absoluter Ordnername: Buchstaben, Ziffern, `_ - .` und `/`, höchstens 40 Zeichen, kein `..`, kein relativer Name, kein Leerzeichen, kein Teil, der mit `.` beginnt, kein leerer Teil, kein `/` am Ende. Alles andere antwortet mit HTTP 400 (`bad dir ...`), und der Slot behält sein Programm. Die Schutzliste und die Namensgrenze (64 Zeichen auf ESP32) gelten für den ganzen Pfad, `/module/` kostet davon 8. Die IDE hat dasselbe Feld neben der Slot-Auswahl, `tc_deploy.mjs` kennt `--dir /module`.

### Schnittstelle für andere Treiber

Ein Tasmota-Treiber (z. B. der HEMS-Treiber), der TinyC-Slots lädt, startet und mit Werten versorgt, nimmt nur diese Funktionen. Signatur und Bedeutung bleiben gleich, auch wenn TinyC innen umgebaut wird; `TinyCLoadFile()`, `TinyCStartVM()`, `tc_slot_active()`, die Share-Tabelle und das Slot-Struct sind intern und können sich ändern. Alle geben bei falscher Slot-Nummer oder fehlendem Programm `false` zurück.

| Funktion | Bedeutung |
|---|---|
| `bool TinyCDrvLoad(uint8_t slot, const char *path)` | Programmdatei in den Slot laden (hält an, was dort lief, startet nicht) |
| `bool TinyCDrvStart(uint8_t slot)` | geladenen Slot starten (`main()` läuft auf der Task des Slots) |
| `bool TinyCDrvMainDone(uint8_t slot)` | `main()` ist fertig (ein reiner Callback-Slot bleibt „halted, aber lebendig“) |
| `bool TinyCDrvActive(uint8_t slot)` | der Slot läuft, oder ist geladen und halted ohne Fehler (grüner Punkt auf `/tc`) |
| `void TinyCDrvSaveSettings(void)` | `/tinyc.cfg` schreiben (Slot-Dateinamen, Autoexec-Flags) |
| `bool TinyCShareSetInt(const char *key, int32_t v)` | die Share-Tabelle, dieselben Schlüssel wie `shareSetInt()` in TinyC |
| `bool TinyCShareGetInt(const char *key, int32_t *v)` | `false`: Schlüssel fehlt, kein Integer, oder die Tabelle war 50 ms belegt (dann bleibt `*v` unverändert) |
| `const char *TinyCDrvFile(uint8_t slot)` | Dateiname, für den der Slot eingestellt ist, `""` = keiner (auch bei falscher Slotnummer); Zeiger in die Einstellungen, bei längerem Gebrauch kopieren |
| `bool TinyCDrvAutoexec(uint8_t slot)` | das Autoexec-Flag des Slots |
| `void TinyCDrvSetAutoexec(uint8_t slot, bool on)` | setzt das Flag in den Einstellungen **und** im geladenen Slot; mit `TinyCDrvSaveSettings()` speichern |
| `const char *TinyCDrvError(uint8_t slot)` | Text des VM-Fehlers des Slots (z. B. `Bounds error`), `nullptr` = kein Fehler; gilt bis zum nächsten Aufruf |
| `int TinyCShareCount(void)` | Größe der Share-Tabelle (`TC_SHARE_MAX`) |
| `bool TinyCShareEntry(int i, char *key, size_t klen, uint8_t *type, int32_t *iv, float *fv, char *str, size_t slen)` | geht die Tabelle durch: `true` = Eintrag `i` ist belegt (`type` 1 = Ganzzahl, 2 = Float, 3 = String), `false` = leer oder die Tabelle war 20 ms belegt; jeder Ausgabezeiger darf `nullptr` sein |

Die Share-Funktionen gibt es nur, wenn die Share-Tabelle eingebaut ist (`TC_USE_SHARE`, auf ESP32 der Normalfall). `TinyCShareSetInt()` / `TinyCShareGetInt()` können nur Ganzzahlen; `TinyCShareEntry()` zeigt jeden Eintrag jedes Typs, nur lesend (`TinyCShareCount()` Einträge, leere liefern `false`).

### Variablen-Abfrage — `_Q()` Makro (Google Charts)

Globale TinyC-Variablen können per HTTP als JSON abgefragt werden, um Live-Dashboards mit Google Charts oder anderen JavaScript-Charting-Bibliotheken zu erstellen.

Das `_Q()` Makro wird zur **Kompilierzeit** in String-Literalen expandiert. Der Compiler ersetzt Variablennamen durch ihre Indizes und Typen — das Binary enthält keine Variablennamen, nur kompakte Index-basierte Abfragen.

**Syntax:** `_Q(var1, var2, ...)`

Der Compiler ersetzt `_Q(...)` durch einen index-kodierten Abfrage-String:
- `<index>i` — int-Skalar
- `<index>f` — float-Skalar
- `<index>s<n>` — char[n] String
- `<index>I<n>` — int-Array mit n Elementen
- `<index>F<n>` — float-Array mit n Elementen

**Beispiel:** Bei den Globalen `float temperature; int counter;` wird der String:
```c
"TinyC+%3F_Q(temperature,counter)"
```
zur Kompilierzeit expandiert zu:
```
"TinyC+%3F0f;1i"
```

**Antwortformat:** JSON-Array in der Reihenfolge der Abfrage:
```json
{"TinyC":[23.5,42]}
```

**Verwendung im WebPage-Callback:**
```c
float temperature = 23.5;
int counter = 0;

void WebPage() {
    webSend("<script>fetch('/cm?cmnd=TinyC+%3F_Q(temperature,counter)')");
    webSend(".then(r=>r.json()).then(d=>{var v=d.TinyC;");
    webSend("// v[0]=temperature, v[1]=counter");
    webSend("});</script>");
}
```

Für einen bestimmten Slot wird die Slot-Nummer vorangestellt:
```
TinyC ?2 0f;1i      → Abfrage aus Slot 2
```

### Boot-Ablauf

Beim Booten liest TinyC `/tinyc.cfg` und:
1. Lädt jede konfigurierte `.tcb`-Datei in ihren Slot
2. Startet automatisch Slots mit gesetztem Autoexec-Flag (`1`)

Wenn keine `/tinyc.cfg` existiert (erster Start), werden keine Programme geladen.

### Ressourcenverbrauch

Jeder VM-Slot verbraucht ca. **3,2 KB RAM** (nur Struct, ohne Programm-Bytecode). Slots werden dynamisch allokiert — nur aktive Slots verbrauchen Speicher. Das Slot-Pointer-Array selbst benötigt nur 24 Bytes. Nicht-autoexec Slots verwenden Lazy Loading: nur der Dateiname (~33 Bytes) wird gespeichert bis zum ersten Start.

| Ressource             | Kosten                       |
|-----------------------|------------------------------|
| Pointer-Array         | 24 Bytes (6 Zeiger)          |
| Pro-Slot Struct       | ~3,2 KB                      |
| Programm-Bytecode     | variabel (malloc)            |
| Heap (alle Arrays)    | max 64 KB **je Slot**, bei Bedarf allokiert |
| Autoexec-Staffelung   | 100 ms Verzögerung zwischen Starts |

⚠️ Die Heap-Obergrenze gilt **je Slot**: sechs geladene Slots könnten also
im Prinzip 6 × 64 KB verlangen — ein Mehrfaches des internen RAMs jedes ESP32
ohne PSRAM. Die Obergrenze ist nicht das Budget; was ein Slot tatsächlich
belegt, ist die Summe seiner Arrays, und das Gerät ist lange vor der
Obergrenze am Ende.

### Callbacks mit mehreren Slots

Jeder Slot erhält seine eigenen Callbacks unabhängig:

- `EverySecond()`, `Every100ms()`, `Every50ms()` — werden an alle aktiven Slots verteilt
- `WebCall()` — jeder Slot kann eigene Sensorzeilen zur Hauptseite hinzufügen
- `JsonCall()` — jeder Slot fügt eigene Telemetriedaten hinzu
- `TaskLoop()` — läuft im eigenen FreeRTOS-Task des Slots (ESP32)
- `CleanUp()` — wird auf allen Slots vor Geräte-Neustart aufgerufen

Geteilte Ressourcen (UDP, SPI, Datei-Handles) sind global — nur ein Slot sollte diese gleichzeitig nutzen.

### Beispiel: Zwei Programme nebeneinander

Slot 0 — Temperaturüberwachung:
```c
int temp = 0;
void EverySecond() { temp = tasm_analog0; }
void WebCall() {
    char buf[64];
    sprintf(buf, "{s}Temperatur{m}%d{e}", temp);
    webSend(buf);
}
int main() { return 0; }
```

Slot 1 — Betriebszeitzähler:
```c
int uptime = 0;
void EverySecond() { uptime++; }
void WebCall() {
    char buf[64];
    sprintf(buf, "{s}Betriebszeit{m}%d s{e}", uptime);
    webSend(buf);
}
int main() { return 0; }
```

Beide zeigen ihre Sensorzeilen gleichzeitig auf der Tasmota-Hauptseite an.

---

## VM-Grenzen

| Ressource | ESP8266 | ESP32 | Browser | Anmerkungen |
|---|---|---|---|---|
| Stack-Tiefe | 64 | 256 | 256 | Operandenstack-Einträge (`TC_STACK_SIZE`) |
| Aufrufrahmen | 8 | 32 | 32 | Maximale Rekursions-/Aufruftiefe (`TC_MAX_FRAMES`) |
| Lokale pro Rahmen | 256 | 256 | 256 | Skalare + kleine Arrays ≤16 inline (`TC_MAX_LOCALS`) |
| Globale Variablen | 64 | 512 | 8192 | Skalare + kleine Arrays ≤16 inline (`TC_MAX_GLOBALS`; harte Obergrenze, nicht anhebbar) |
| Codegröße | 4 KB | 128 KB | unbegrenzt | `TC_MAX_PROGRAM`; ESP32 fällt bei DRAM-Mangel auf PSRAM zurück. Der Simulator prüft nichts — ein Programm, das dort läuft, kann das Gerät trotzdem ablehnen |
| Heap-Speicher | 8 KB | 64 KB | 64 KB | Für Arrays >16 Elemente (autom. Allokation); Obergrenze, keine Reservierung — wächst nach Bedarf. Der ESP32-Wert ist `TC_MAX_HEAP` und in `user_config_override.h` anhebbar |
| Heap-Handles | 8 | 128 | 32 | Max. gleichzeitige Heap-Allokationen (`TC_MAX_HEAP_HANDLES`) |
| Konstantenpool | 64 | 1024 | unbegrenzt | Zeichenketten- & Float-Konstanten (DRAM, ESP32 fällt auf PSRAM zurück). `TC_MAX_CONSTANTS`, in `user_config_override.h` anhebbar; der Lader meldet `constant pool truncated`, wenn ein Programm mehr mitbringt. Der Index im `.tcb` ist 16 Bit, das Format endet also bei 65536 |
| Instruktionen je Callback | 20.000 | 200.000 | 200.000 | `TC_CALLBACK_MAX_INSTR` — Wachhund für EINEN Callback-Aufruf; wird er überschritten, meldet das Log `Instruction limit in '<name>'` und der Aufruf bricht ab. `main()` ist so **nicht** begrenzt (siehe nächste Zeile); der Simulator stoppt `main()` zusätzlich bei 50 Mio. |
| Instruktionen je Tick | 500 | 1.000 | n/a | `TC_INSTR_PER_TICK` — wie weit ein dauerhaft laufendes `main()` je 50-ms-Tick kommt, danach wird fortgesetzt. Zur Laufzeit mit `TinyCExec <n>` einstellbar |
| GPIO-Pins | 18 | 21–55 | keine Prüfung | `MAX_GPIO_PIN` aus Tasmotas eigenem Template — **je Chip**: klassischer ESP32 40, C2 21, C3 22, C5 29, C6 31, S2 47, S3 49, P4 55. Ein Pin außerhalb des Bereichs wird stillschweigend ignoriert, nicht gemeldet |
| Datei-Handles | 4 | 4 | 8 | Gleichzeitig geöffnete Dateien (`TC_MAX_FILE_HANDLES`) |
| VM-Slots | 1 | 6 | 1 | Gleichzeitige Programme (`TC_MAX_VMS`) |
| Dateiname eines Programms | 32 | 64 | n/a | Längster Pfad eines Programms im Slot (`TC_FILENAME_MAX`, die NUL mitgezählt): **31 / 63 Zeichen einschließlich führendem `/` und `.tcb`**, also ein Name von 26 / 58 Zeichen. Bis 1.6.73 waren es auch auf dem ESP32 32, ein längerer Name wurde gekürzt, verlor seine Endung, und die Persist-Datei überschrieb das Programm. Ein längerer Name wird jetzt beim Hochladen mit 400 abgelehnt |
| Cross-VM-Share | n/a | 32 Keys | n/a | Treiber-globale Share-Tabelle (`TC_SHARE_MAX`). Nur ESP32 — Tabelle und Syscalls werden bei `TC_MAX_VMS` = 1 komplett wegkompiliert |

**ESP32 PSRAM-Fallback (seit v1.3.19):** `TC_MAX_PROGRAM` von 64 KB auf 128 KB angehoben. Bytecode-Puffer (`s->program`) und Konstantendaten-Pool (`vm->const_data`) werden zuerst aus dem internen DRAM allokiert; bei OOM fällt die Allokation automatisch auf `heap_caps_malloc(MALLOC_CAP_SPIRAM)` zurück. Kleine/normale Skripte bleiben im schnellen statischen RAM; nur sehr große Programme (100+ KB) landen im PSRAM. Ein `AddLog`-INFO-Eintrag wird ausgegeben, wenn der PSRAM-Pfad genutzt wird.

---

## Gerätedateiverwaltung (IDE)

### IDE-Installation

Die IDE-Datei (`tinyc_ide.html.gz`) kann entweder auf dem **Flash-Dateisystem** oder der **SD-Karte** liegen — je nachdem, welches als Benutzer-Dateisystem (`ufsp`) gemountet ist. Laden Sie `tinyc_ide.html.gz` über die Tasmota-Seite **Dateisystem verwalten** hoch.

> **Hinweis:** TinyC-Skripte und Datendateien (`.tc`, `.tcb` usw.) werden ebenfalls auf dem Benutzer-Dateisystem (`ufsp`) gespeichert.

### Dateioperationen

Die IDE-Werkzeugleiste enthält Steuerelemente zur Verwaltung von Dateien auf dem Tasmota-Gerätedateisystem:

- **Gerätedateien-Dropdown** — Listet alle Dateien auf dem Gerät auf. Wählen Sie eine Datei, um sie in den Editor zu laden. Die Liste zeigt Dateiname und Größe (z.B. `config.tc (1.2KB)`).
- **Datei-Speichern-Schaltfläche** — Speichert den aktuellen Editorinhalt als Datei auf dem Gerät. Fragt nach einem Dateinamen (Standard ist der aktuelle Dateiname).
- **Automatische Aktualisierung** — Die Dateiliste wird automatisch aktualisiert, wenn die Geräte-IP eingegeben oder geändert wird, und nach jedem Speichervorgang.

Alle Dateioperationen verwenden den `/tc_api`-Endpunkt mit CORS-Unterstützung, sodass die IDE von jedem Browser aus verwendet werden kann — sie muss nicht vom Gerät bereitgestellt werden.

### API-Endpunkte

| Endpunkt | Methode | Beschreibung |
|----------|---------|-------------|
| `/tc_api?cmd=listfiles` | GET | Gibt JSON-Liste der Dateien zurück: `{"ok":true,"files":[{"name":"x","size":123},...]}` |
| `/tc_api?cmd=readfile&path=/name` | GET | Gibt Dateiinhalt als Klartext zurück |
| `/tc_api?cmd=readfile&path=/name@von_bis` | GET | Gibt zeitgefilterte CSV-Daten zurück (siehe unten) |
| `/tc_api?cmd=writefile&path=/name` | POST | Schreibt POST-Body in Datei, gibt `{"ok":true,"size":N}` zurück |
| `/tc_api?cmd=deletefile&path=/name` | GET | Löscht eine Datei vom Dateisystem |

### Geschützte Dateien (`.secret`)

Zugangsdaten, die ein Projekt in eigenen Dateien hält (FTP-Login, Passwörter), gehören in eine Datei, deren Name **auf `.secret` endet** (Groß-/Kleinschreibung egal), zum Beispiel `/ftp.secret`.

- Die Firmware **gibt so eine Datei nicht heraus und lässt sie von außen nicht ändern**: Download auf Port 82, Upload auf Port 83 und `/tc_api` `readfile` / `writefile` / `deletefile` lehnen sie ab. Geprüft wird nur der Dateiname ohne Pfad (jeder Ordner, auch die Kopie auf SD oder USB-Stick; ein angehängter `@von_bis`-Bereich wird ignoriert).
- **TinyC-Programme lesen und schreiben sie ganz normal** (`fopen`, `fread`, ... und die Dateifunktionen von `common/cfg.tc`).
- Auf diesen Wegen ebenfalls gesperrt: `eebus_key.der`, `tlskey`, `.settings*`, `.drvset*`, `.snsset*`; Schreiben zusätzlich für `eebus_cert.der`, `eebus_peer.txt`, `eebus_cs_trust.txt`, `eebus_cs_typ.txt` und `eebus_cs.txt`.
- Es ist eine **Vereinbarung, nichts Automatisches**: Ein Passwort in einer normalen Datei (zum Beispiel `/ftp.cfg`) ist nicht geschützt.
- Es schützt gegen Versehen und fremde Webseiten, **nicht gegen einen gezielten Angreifer im Netz**. Setzt ein Web-Passwort (`WebPassword`): `/tc_api` fragt es dann ebenfalls ab.
- **Nicht abgedeckt:** die Seite des Tasmota-Dateimanagers (Benutzerdateisystem). Sie ist nur durch das Web-Passwort geschützt und sperrt `.secret` nicht.

### Zeitbereichs-gefilterter Dateizugriff

Hängen Sie `@von_bis` an den Dateipfad an, um nur Zeilen innerhalb eines Zeitbereichs aus einer CSV-Datendatei zu extrahieren. Dies ist nützlich für die Bereitstellung von IoT-Zeitreihendaten an Chart-Bibliotheken.

**URL-Format:**
```
/tc_api?cmd=readfile&path=/data.csv@TT.MM.JJ-HH:MM_TT.MM.JJ-HH:MM
```

**Beispiel:**
```
/tc_api?cmd=readfile&path=/sml.csv@1.1.24-00:00_31.1.24-23:59
```

Sowohl das deutsche (`TT.MM.JJ HH:MM`) als auch das ISO-Format (`JJJJ-MM-TTTHH:MM:SS`) werden unterstützt. Der `_` (Unterstrich) trennt die Von- und Bis-Zeitstempel.

**Antwort:** Die Kopfzeile (erste Zeile) wird immer eingeschlossen, gefolgt von nur den Datenzeilen, deren Zeitstempel in der ersten Spalte innerhalb `[von..bis]` liegt. Zeilen nach dem Endzeitstempel werden effizient übersprungen (frühzeitiger Abbruch).

**Leistungsoptimierung:** Wenn eine Indexdatei existiert (gleicher Name mit `.ind`-Erweiterung, enthaltend `Zeitstempel\tByte-Offset`-Zeilen), werden Byte-Offsets verwendet, um direkt zur Startposition zu springen. Andernfalls wird eine geschätzte Positionssuche basierend auf dem ersten und letzten Zeitstempel der Datei durchgeführt (ähnlich wie Scripters `opt_fext`).

### Port 82 Download-Server (ESP32)

Für große Datenbankdateien kann der zeitgefilterte Dateizugriff auf Port 80 die Haupt-Webserver-Schleife blockieren. TinyC enthält einen dedizierten **Port 82 Download-Server**, der Dateien in einem FreeRTOS-Hintergrund-Task bereitstellt und das Gerät während großer Übertragungen reaktionsfähig hält.

**URL-Format:**
```
http://<ip>:82/ufs/<dateiname>
http://<ip>:82/ufs/<dateiname>@von_bis
```

**Beispiele:**
```
http://192.168.1.100:82/ufs/sml.csv
http://192.168.1.100:82/ufs/sml.csv@1.1.24-00:00_31.1.24-23:59
```

**Eigenschaften:**
- Läuft in einem dedizierten FreeRTOS-Task (angeheftet an Core 1, Priorität 3)
- Blockiert nicht die Tasmota-Hauptschleife oder Weboberfläche
- Unterstützt die gleiche `@von_bis` Zeitbereichsfilterung wie `/tc_api` readfile
- Verwendet Chunked-Transfer-Encoding für gefilterte Antworten
- Content-Disposition-Header für Browser-Download
- Ein Download gleichzeitig (gibt HTTP 503 zurück wenn beschäftigt)
- Automatische MIME-Typ-Erkennung (`.csv`/`.txt` = text/plain, `.html`, `.json`)
- Der Port kann durch Definition von `TC_DLPORT` vor der Kompilierung geändert werden (Standard: 82)

### Typischer Arbeitsablauf

1. Geräte-IP in die Werkzeugleiste eingeben
2. Das **Gerätedateien**-Dropdown füllt sich automatisch mit allen Dateien auf dem Gerät
3. Datei auswählen, um sie in den Editor zu laden — oder neuen Code schreiben
4. **Datei speichern** klicken, um den Quellcode auf dem Gerät zu speichern (z.B. als `myapp.tc`)
5. **Auf Gerät ausführen** klicken, um zu kompilieren, die `.tcb`-Binärdatei hochzuladen und die Ausführung zu starten

So können Sie TinyC-Quelldateien zusammen mit ihrem kompilierten Bytecode auf dem Gerät aufbewahren, was das Bearbeiten von Programmen direkt ohne lokale Dateispeicherung erleichtert.

## Tastenkürzel (IDE)

| Tastenkürzel      | Aktion                |
|--------------------|-----------------------|
| Ctrl + Enter       | Kompilieren           |
| Ctrl + Shift + Enter | Kompilieren & Ausführen |
| Ctrl + S           | Datei speichern       |
| Ctrl + O           | Datei öffnen         |
| Ctrl + F           | Suchen                |
| Enter (in Suche)   | Nächstes finden      |
| Shift + Enter (in Suche) | Vorheriges finden |
| Escape             | Suchleiste schließen |
| Tab (im Editor)    | 4 Leerzeichen einfügen |

---

## Beispiele

Die IDE enthält 19 sofort einsatzbereite Beispiele im Dropdown "Beispiel laden..." — von einfachem Blinken bis zu Wetterstationsempfängern und interaktiven WebUI-Dashboards.

### Hello World
```c
int main() {
    printStr("Hello, TinyC!\n");
    return 0;
}
```

### LED-Blinken
```c
#define LED 2
#define INPUT         0x01
#define OUTPUT        0x03
#define INPUT_PULLUP  0x05
#define INPUT_PULLDOWN 0x09

int main() {
    gpioInit(LED, OUTPUT);
    while (true) {
        digitalWrite(LED, 1);
        delay(500);
        digitalWrite(LED, 0);
        delay(500);
    }
    return 0;
}
```

### Fibonacci
```c
int fib(int n) {
    if (n <= 1) return n;
    return fib(n - 1) + fib(n - 2);
}

int main() {
    for (int i = 0; i < 10; i++) {
        print(fib(i));
    }
    return 0;
}
```

### Zeichenkettenoperationen
```c
int main() {
    char greeting[32] = "Hello";
    char name[16] = "World";
    char buf[64];

    // Klassischer Funktionsstil
    strcpy(buf, greeting);
    strcat(buf, ", ");
    strcat(buf, name);
    strcat(buf, "!\n");
    printString(buf);       // Hello, World!

    // Dasselbe mit +-Operator
    buf = greeting;
    buf += ", ";
    buf += name;
    buf = buf + "!\n";
    printString(buf);       // Hello, World!

    // Formatierte Zeichenketten
    char line[64];
    sprintf(line, "count = %d", 42);
    printString(line);      // count = 42

    // Mehrere Werte mit sprintfAppend
    char report[128];
    sprintf(report, "Sensor %d", 1);
    sprintfAppend(report, " name=%s", name);
    sprintfAppend(report, " temp=%.1f", 23.5);
    printString(report);    // Sensor 1 name=World temp=23.5

    return 0;
}
```

### Bubble Sort
```c
void bubbleSort(int arr[], int n) {
    for (int i = 0; i < n - 1; i++) {
        for (int j = 0; j < n - i - 1; j++) {
            if (arr[j] > arr[j + 1]) {
                int temp = arr[j];
                arr[j] = arr[j + 1];
                arr[j + 1] = temp;
            }
        }
    }
}

int main() {
    int data[8] = {64, 34, 25, 12, 22, 11, 90, 1};
    bubbleSort(data, 8);
    for (int i = 0; i < 8; i++) {
        print(data[i]);
    }
    return 0;
}
```

### WebUI-Dashboard
```c
int power;
int brightness;
int mode;

void WebUI() {
    int page = webPage();
    if (page == 0) {
        webToggle(power, "Power");
        webSlider(brightness, 0, 100, "Brightness");
    }
    if (page == 1) {
        webPulldown(mode, "Mode", "Off|Auto|Manual");
    }
}

int main() {
    webPageLabel(0, "Controls");
    webPageLabel(1, "Settings");
    brightness = 50;
    return 0;
}
```

---

## Unterschiede zu Standard-C

| Merkmal | Standard-C | TinyC |
|---|---|---|
| Zeiger (Daten) | Volle Unterstützung | **Nicht unterstützt** (kein `int *p`, kein `&x` auf Skalare, keine Zeigerarithmetik). Zeichenketten sind `char arr[N]` statt `char*`; Arrays werden ohnehin per Referenz an Funktionsparameter übergeben; Referenzparameter `int& a` (seit 1.4.3) decken den üblichen Fall „mehrere Rückgaben / Aufrufer ändern" ab |
| Funktionszeiger | Volle Unterstützung | **Unterstützt seit 1.4.1** — über `typedef`: `typedef int (*cmp_fn)(int,int); cmp_fn fn = my_function; fn(a, b);`. Als Lokale, Globale, Parameter und **Struct-Felder** (seit 1.4.2). Nicht enthalten: Inline-Deklaration `void (*p)(int)` ohne `typedef`, `&fn` (bloßes `fn` nutzen), Vergleich `fn1 == fn2`, Rückgabe eines Funktionszeigers, Lambdas, Signaturprüfung bei der Zuweisung |
| Structs | Volle Unterstützung | Unterstützt: skalare Felder (`int`, `float`, `char`, `bool`), Array-Felder (`char text[32]`), Member-Zugriff **einschließlich verschachtelter Structs** (`o.tl.x`, korrekte Offset-Arithmetik), Initialisierungslisten, Zuweisung ganzer Structs, Struct als Parameter und Rückgabewert, `sizeof(Tag)`, Funktionszeiger-Felder (seit 1.4.2). Nicht enthalten: selbstbezügliche Structs (`struct Node { Node next; }` braucht Zeiger), 2D-Array-Felder, Unions, Bitfelder, benannte Initialisierer, Struct-Gleichheit `a == b` |
| Referenzparameter | C++-Merkmal | **Unterstützt seit 1.4.3** — `void swap(int& a, int& b)` für Skalare per Referenz (`int`, `float`, `char`). Mehrere Rückgaben, zusammengesetzte Zuweisung direkt am Referenzparameter (`n += 5`), Globals als Referenzargument. Das Argument muss ein **einfacher Variablenname** sein (lokal oder global); Array-Elemente, Struct-Felder und Heap-Arrays erzeugen einen klaren Übersetzungsfehler. Der Typ wird noch nicht streng geprüft — `float` an ein `int&` übersetzt still falsch |
| Enums | Volle Unterstützung | Unterstützt: benannte/anonyme Enums, negative Werte, Auto-Inkrement, innerhalb von Funktionen |
| Dynamischer Speicher | malloc/free | Auto-Heap für Arrays >16 Elemente (kein explizites malloc) |
| Mehrdimensionale Arrays | `int a[3][4]` | **2D unterstützt seit 1.3.38** — `char buf[N][M]`, `int grid[R][C]`, `float coef[R][C]`. Elementzugriff `arr[i][j]`, Zeilenübergabe `func(arr[i])` an 1D-Array-Parameter, `strcpy`/`strcat`/`strcmp` auf Zeilen, `sprintf("%s", arr[i])` bei 2D-`char`. Zeilenreferenzen erfordern Heap-Speicherung. 3D und höher **nicht unterstützt**; 2D-Literal-Initialisierer (`int m[2][3] = {{1,2,3},{4,5,6}}`) noch nicht — stattdessen in `main()` füllen |
| Zeichenkettentyp | `char*` | Nur `char arr[N]` — keine Zeigerarithmetik. `char name[] = "Literal"` leitet die Größe ab. Zusätzlich der gepackte `byte[]` (seit 1.6.56), der als Textpuffer ein vollwertiger Ersatz für `char[]` ist und ein Viertel des Speichers braucht. Zeichenkettenoperationen (`strReplace`, `strStartsWith`/`strEndsWith`/`strContains`, `strToUpper`/`strToLower`, `strTrim`, `strSub`, `strToken`) — siehe [Zeichenkettenmanipulation](#zeichenkettenmanipulation) |
| Präprozessor | Volles CPP | `#define` (Konstanten + funktionsähnliche Makros), `#ifdef`/`#ifndef`/`#if`/`#else`/`#endif`/`#undef`, `#include "file.tc"` (Text-Paste zur Compile-Zeit, rekursiv, zyklus-sicher) |
| Header-Dateien | `#include` | `#include "file.tc"` unterstützt — Text-Paste vor der Präprozessor-Verarbeitung; Auflösung ist projekt-relativ (IDE) bzw. geräte-FS-relativ (`/cedit`) |
| typedef | Volle Unterstützung | Unterstützt: primitive Aliase, benannte Struct-Aliase, anonyme Struct-typedefs, verkettete Aliase, lokale typedefs, Funktionszeiger-typedefs (ab 1.4.1) |
| `const` | Typgeprüft | Akzeptiert (Dokumentationshinweis, zur Laufzeit nicht erzwungen) |
| `static` lokale Variablen | Volle Unterstützung | Unterstützt: nullinitialisiert, bleibt zwischen Aufrufen erhalten. Nicht-null-Initialisierer werden nicht ausgeführt |
| sizeof | Volle Unterstützung | Nur zur Übersetzungszeit: `sizeof(typ)` und `sizeof(name)` unterstützt; `sizeof(ausdruck)` nicht unterstützt. Siehe [sizeof-Operator](#sizeof-operator) |
| Ternärer Operator `?:` | Volle Unterstützung | Unterstützt, auch verschachtelt; **String-Zweige** (`cond ? "a" : "b"`, Literale und/oder `char[]`) direkt als String-Argument nutzbar (`sprintf` `%s`, `addLog`, `strcpy`, `webSend`, `responseCmnd`, …) — eine Zeigerauswahl, ohne Kopie. Siehe [Ternärer Operator](#ternärer-operator) |
| do-while | Volle Unterstützung | Unterstützt |
| Zusammengesetzte Zuweisungen | Volle Unterstützung | Unterstützt: `+=` `-=` `*=` `/=` `%=` `&=` `\|=` `^=` `<<=` `>>=` |
| Hex-Escape `\xNN` | Volle Unterstützung | Unterstützt in String- und Char-Literalen |
| goto | Volle Unterstützung | **Nicht unterstützt** |
| Variadische Benutzerfunktionen | `va_list` usw. | **Nicht unterstützt** (nur `sprintf`/`sprintfAppend` akzeptieren mehrere Argumente per Compiler-Expansion) |
| Standardbibliothek | stdio, stdlib | Nur eingebaute Funktionen (siehe [Eingebaute Funktionen](#eingebaute-funktionen)) |

---

*Generiert aus TinyC-Quellcode — lexer.js, parser.js, codegen.js, opcodes.js, vm.js*
