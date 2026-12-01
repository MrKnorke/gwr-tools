# GWR Tools

Eine moderne Toolbox für Guild Wars (Reforged), die sich bedient wie GWToolbox++, technisch aber neu aufgebaut ist: ein Launcher mit Kacheln, eine Symbolleiste im Spiel auf **Strg+F12** und Plugins als eigene DLLs. Der **Healbot** aus der GWR-Hub-App ist als erstes Plugin dabei.

## Bedienung

### Launcher (`GWR-Tools.exe`)

- Alle Module und Plugins erscheinen als **Kacheln**. Oben **suchst** du nach Name, Beschreibung, Tag oder Kategorie, die **Filter-Chips** (Alle, Aktiv, Widgets, Fenster, Tools, Plugins) zeigen die Anzahl.
- Der **Schalter** auf einer Kachel lädt das Modul ins Spiel oder entlädt es. Das **Leisten-Symbol** daneben legt fest, ob es in der Strg+F12-Leiste erscheint. Ein Klick auf die Kachel zeigt rechts die Details.
- **GW-Launcher-Plugins**: Der kleine Import-Button oben rechts öffnet das Plugin-Fenster. *Import from GW Launcher* übernimmt alles aus `Dokumente\GW Launcher\plugin` (Texturmods `.tpf`/`.zip`, `.dll`) samt `gMod.dll`, *Browse files...* einzelne Dateien. Die Kopien liegen in `game-plugins\` im Einstellungsordner. Jedes Plugin erscheint als Kachel unter **Plugins** und wird dort ein- und ausgeschaltet. Aktive Plugins lädt **Play** automatisch: Gw.exe startet angehalten, `gMod.dll` (mit `modlist.txt`) und DLL-Plugins werden geladen, dann läuft das Spiel weiter, wie bei GW Launcher.
- **Guild Wars**: Jeder laufende Client wird nach spätestens einer Sekunde angezeigt. **GWR Tools starten** lädt die Toolbox in diesen Client, **Unload** entfernt sie wieder sauber. Mit *Automatisch starten* passiert das bei jedem neuen Client von selbst, mit *Launcher nach Start schließen* verhält sich das Fenster wie der alte Toolbox-Launcher.
- **Strg+F12-Leiste**: Vorschau der Symbole in ihrer Reihenfolge. Per Drag & Drop umsortieren, per Klick festlegen, was beim Spielstart sichtbar ist.
- **Allgemein**: Hotkey der Leiste (Tastennamen wie im GWR Hub, z. B. `Strg+F12`, `alt+f11`), UI-Größe im Spiel, Namen unter den Symbolen.
- Alle Änderungen werden sofort gespeichert und von laufenden Clients **live übernommen**. Umgekehrt sieht der Launcher, was im Spiel geändert wurde.

Kommandozeile im Stil des alten Launchers:

```powershell
.\GWR-Tools.exe --inject            # in alle Clients laden, Fehler als Meldung
.\GWR-Tools.exe --inject --pid 1234 # nur in diesen Client
.\GWR-Tools.exe --quiet             # wie --inject, ohne Meldungsfenster
```

### Im Spiel

- **Strg+F12** blendet oben am Bildschirmrand die Leiste mit den Symbolen aller aktiven Module ein (**Esc** oder erneut Strg+F12 schließt sie).
  - **Klick** auf ein Symbol: Widget ein-/ausblenden bzw. Fenster öffnen/schließen. Hervorgehoben = sichtbar.
  - **Rechtsklick**: Einstellungen dieses Moduls.
  - **Zahnrad**: Einstellungsfenster mit denselben Kacheln wie im Launcher, plus den Einstellungen jedes Moduls.
- Solange die Leiste offen ist, lassen sich **Widgets verschieben** (Umrandung sichtbar). Ist sie zu, lassen Widgets jeden Klick zum Spiel durch.
- Bei ausgeblendeter Spiel-UI (Strg+Shift+H) und in Zwischensequenzen ist auch GWR Tools ausgeblendet.
- Module, die im Spiel handeln (Healbot), pausieren automatisch in **PvP**, auf Ladebildschirmen und in der Charakterauswahl.

### Module

| Modul | Art | Inhalt |
|---|---|---|
| Clock | Widget | Uhrzeit, 12/24 h, optional Sekunden |
| Instance Timer | Widget | Zeit seit Betreten der Karte (Run-Timer) |
| Target Health | Widget | HP des Ziels in %, absolut wenn bekannt, Balken |
| Countdown & Stopwatch | Fenster | Timer aus dem GWR Hub: Presets 30s–30m, ±-Schritte, Ton alle 30 s und bei 00:00 |
| Notes | Fenster | Eigene Notizen, automatisch gespeichert |
| Info | Tool | Karte, Distrikt, Positionen, IDs (Klick kopiert) |
| Skillbar | Widget | Recharge-Zeiten auf der Skillleiste, Färbung nach Restdauer des Effekts, optionaler Effekt-Monitor je Skill |
| Effect Durations | Widget | Restzeit auf den Effekt-Icons, Vanquish-Zähler auf dem Hard-Mode-Icon, Korrektur der Aspekte (Urgoz/Deep) |
| Bonds | Widget | Gehaltene Verzauberungen und Refrains je Gruppenmitglied neben dem Gruppenfenster; Klick wirkt, erneuter Klick entfernt |
| Target Info | Fenster | Ziel im Guild Wars Wiki: Infobox, Skills, Drops, Rüstung, Notizen |
| Travel | Fenster | Außenposten suchen, Distrikt, Favoriten, Neuversuch bei vollem Distrikt, `/tp <Name oder Alias> [ae/ee/de/…]` |
| Pcons | Fenster | Hält gewählte Verbrauchsgüter aktiv (Cons, Süßigkeiten, Alkohol, Lunars, Stadt-Speedboost, XP-Rollen) |
| Builds | Fenster | Team-Builds: in den Gruppenchat posten, laden, Pcons je Build, Import `[Name;Code]` aus der Zwischenablage |
| Hero Builds | Fenster | Heldenteams: Helden hinzufügen, Templates laden, Verhalten setzen, Normal/Hard Mode |
| Hotkeys | Fenster | Eigene Tasten/Maustasten: Chat, Item, Buff ab/an, NPC anvisieren, Laufen, Dialog, Modul zeigen, Pcons, Build, Helden flaggen |
| Alcohol | Widget | Restzeit der aktuellen Alkoholstufe (Lunars und Salate werden herausgefiltert) |
| Latency | Widget | Aktueller und durchschnittlicher Ping, `/ping` postet ihn im Gruppenchat |
| Vanquish | Widget | Besiegte und verbleibende Gegner beim Vanquishen im Hard Mode |
| Damage | Widget | Schaden und Heilung je Gruppenmitglied als Balken am Gruppenfenster, DPS, `/dmg` Rangliste |
| Daily Quests | Fenster | Zaishen Mission/Bounty/Combat/Vanquish, Wanted, Vanguard, Nicholas, Wochenboni für die nächsten Tage; `/zm /zb /zc /zv /nicholas /weekly [tomorrow]` |
| Chat Commands | Tool | `/chest /deposit /withdraw /dialog /target /dropbuff /hm /nm /tick /enter /leave /load /scwiki /resize /fps /show /hide /gwr`, `/gwrhelp` |
| Minimap | Widget | Radar mit begehbarem Gebiet, Agenten nach Art, Reichweitenkreisen, Kameradrehung, Mausrad-Zoom, Klick zum Anvisieren |
| Mission Map | Widget | Agenten und Kompassradius auf der Missionskarte (U), Klick zum Anvisieren |
| World Map | Widget | Weltkarte (M): alle Außenposten und Gebiete aufgedeckt, Quest-Markierungen (Klick = aktive Quest), Elite-Skill-Bosse nach Profession/Kampagne mit allen erbeutbaren Skills und Drops (aus dem Wiki), Ortsnamen, gesperrte Gebiete, eigene Position, Strg+Klick reist |
| Trade | Fenster | Kamadan- (oder Ascalon-)Handelschat live von kamadan.gwtoolbox.com, Suche, Stichwort-Alarme im Chat, `/trade <Text>` |
| Market | Fenster | Artikel und Kauf-/Verkaufsangebote von gwmarket.net, live, mit Favoriten |
| Account Inventory | Fenster | Merkt sich die Items aller Charaktere und der Truhe; alles auf einmal durchsuchen |
| **Healbot** | Plugin | Raster aus dem GWR Hub, siehe unten |

Alle Module ab Skillbar sind Portierungen der gleichnamigen GWToolbox++-Features. Gegenüber dem Original fehlt noch:

- **Skill-Icons**: GWToolbox liest sie aus `Gw.dat`. Bonds zeigt stattdessen Kürzel (z. B. „PB“) in Professionsfarbe, Target Info keine Bilder.
- **Pcons**: kein Nachfüllen aus der Truhe, keine Auswahl pro Charakter.
- **Travel**: keine Zaishen-Knöpfe, keine Reise nach Urgoz/Deep per Schriftrolle, kein „nächster Außenposten“ für Explorable-Gebiete.
- **Effect Durations**: keine Geister-Timer (die nötige GWCA-Funktion fehlt in dieser GWCA-Version).
- **Hotkeys**: nicht übernommen sind Ausrüstung wechseln, Spiel-Tasten senden, Tier-Befehle, Gruppen und Bedingungen „in Reichweite eines NPCs“.
- **Builds**: kein Reroll auf einen anderen Charakter, keine Skill-Sperren für Helden, kein Import der GWToolbox-Builddateien.
- **Damage**: keine Aufschlüsselung des Zustandsschadens.
- **Minimap**: eigene ImGui-Darstellung statt GWToolbox' Direct3D-Renderer; keine Pings, Markierungen, eigenen Linien oder Effekt-Kreise.
- **Mission Map**: nur Agenten, Kompassradius und Klick-Anvisieren; keine Wegkarte und Routenlinien.
- **World Map**: Elite-Bosse als Rauten in Professionsfarbe statt Skill-Bildern; „bereits erbeutet“ wird nur für die eigenen Professionen erkannt; keine Portal-Verbindungen und Routenlinien.
- **Market**: nur Stöbern, kein eigener Shop.
- **Inventar**: kein „Alles bergen“, keine Strg+Klick-Verschiebungen, keine Inventarsortierung.
- **Chat Commands**: von den rund 50 GWToolbox-Befehlen sind die gängigsten übernommen (Liste mit `/gwrhelp`).

### Healbot

Ein Raster, das du über das Gruppenfenster legst: **Reihen = Gruppenmitglieder** (1–8), **Spalten = Fertigkeiten** (1–8, Standard 4). Ein **Mausklick auf Zelle (Reihe, Spalte)** wählt das Gruppenmitglied aus und setzt nach *Delay select → skill* (20–300 ms, Standard 100 ms) die Fertigkeit ein. Wie in der App:

- **Edit-Modus**: deutlicher Rahmen und Reihennummern. Ziehen verschiebt das Raster, die rechte bzw. untere Kante und die Ecke ändern die Größe, das **Schloss** oben rechts fixiert es.
- **Gesperrt**: dezent, Zellen sind aktiv. Während eine Folge läuft, werden weitere Klicks ignoriert (Watchdog nach 1,5 s).
- **Auge** über dem Raster: Raster ein-/ausblenden (oder über die Strg+F12-Leiste).
- **Spaltenfarben** (Rot, Gelb, Blau, Grün, Weiß), sehr transparent, damit die HP-Balken sichtbar bleiben.
- **Gespeicherte Konfigurationen**: Name + *Save*, gleicher Name (Groß-/Kleinschreibung egal) überschreibt, *Load* stellt wieder her, zweimal *X* löscht. Bis zu 30, Namen bis 32 Zeichen.

Zwei Arten, einen Klick auszuführen:

1. **Direkt (empfohlen)**: Ziel wechseln und Fertigkeits-Slot über die Spiel-API einsetzen (wie GWToolbox' Bonds-Widget). Keine Tastenbelegung nötig, die Spalte bestimmt den Slot 1–8.
2. **Tasten (wie die App)**: erst die **Auswahltaste** der Reihe (deine Taste für „Gruppenmitglied N auswählen“, z. B. `F1`), dann die **Skill-Taste** der Spalte (Standard `1`, `2`, `3`, `4`). Tastennamen wie im GWR Hub (`strg+3`, `einfg`, `1 (ZB)` …), gesendet als Scancodes einer deutschen Tastatur. Schlägt die Auswahltaste fehl, wird keine Skill-Taste gesendet.

**Align to party window** legt das Raster genau auf die HP-Balken des Gruppenfensters und setzt die Reihen auf die Gruppengröße.

## Technik

| | GWToolbox++ | GWR Tools |
|---|---|---|
| Sprache / Build | C++, vcpkg, viele Abhängigkeiten | C++23, CMake-Presets, FetchContent, 3 Bibliotheken |
| UI | Dear ImGui (älter) | Dear ImGui 1.93.1, eigenes Theme, Vektor-Icons, DPI-fähig |
| Einstellungen | INI | JSON mit compile-time Reflection (glaze 9.1) |
| Launcher | Prozessauswahl | Kachel-Konfiguration, gleiche UI-Bibliothek wie im Spiel |
| Plugins | C++-Klassen über DLL-Grenzen | versionierte ABI (`kAbiVersion`), nur C-Typen über die Grenze |
| Tests | – | Catch2 3.16, 45 Testfälle (inkl. Plugin-Laden, Wiki-Parser, Daily-Rotation) plus 3 Live-Netzwerktests |
| Spiel-API | GWCA | GWCA 4.8.10 (vorkompiliert aus GWToolbox++, Quelltext nicht öffentlich) |

Alles ist 32-Bit (x86), weil `Gw.exe` ein 32-Bit-Prozess ist. Exe und DLLs sind statisch gegen die C++-Laufzeit gelinkt, es ist also keine VC++-Redistributable nötig.

### Aufbau

```
CMakeLists.txt, CMakePresets.json   Build (Presets vs2026, vs2022, ninja-x86)
cmake/                              Compiler-Optionen, Abhängigkeiten (FetchContent)
third_party/gwca/                   GWCA: Header, gwca.lib, gwca.dll (MIT)
src/common/                         Katalog, Profil (JSON), Pfade, Tastennamen, Log
src/ui/                             Theme, Icons, Widgets, Kachelansicht (Launcher + Spiel)
src/sdk/                            Plugin-Schnittstelle (IModule, HostApi, ModuleBase, Widget-Helfer)
src/launcher/                       GWR-Tools.exe: D3D11-Fenster, Prozesse, Injektion
src/core/                           gwr_core.dll: GWCA, DX9-Overlay, Strg+F12-Leiste, Module
src/core/src/modules/               eingebaute Module (inkl. Stufe-1-Portierungen aus GWToolbox)
src/core/src/game/                  Spiel-Helfer: Textdekodierung, Gruppenfenster, Karten-Geometrie, Chat-Warteschlange, Build-Lader, HTTP, WebSocket, Wiki-Parser, Handelsprotokolle
plugins/healbot/                    Healbot-Plugin (+ plugin.json)
tests/                              Unit-Tests
scripts/build.ps1                   bauen, testen, dist\GWR-Tools.zip erstellen
scripts/update-gwca.ps1             GWCA aus GWToolbox++ aktualisieren
```

Ablauf im Spiel: Der Launcher lädt `gwr_core.dll` per `CreateRemoteThread(LoadLibraryW)`. Die DLL lädt `gwca.dll` aus ihrem eigenen Ordner (verzögertes Laden), initialisiert GWCA und hängt sich in Render-Callback, Game-Thread und Fensterprozedur. Beim ersten Frame startet sie ImGui auf dem D3D9-Gerät, liest `profile.json` und lädt die aktivierten Module bzw. Plugin-DLLs.

### Dateien

- `%LOCALAPPDATA%\GWR-Tools\profile.json`: aktive Module, Sichtbarkeit, Leiste, Hotkey (Launcher und Spiel teilen sie)
- `%LOCALAPPDATA%\GWR-Tools\modules\<id>.json`: Einstellungen je Modul (z. B. Healbot-Raster und Konfigurationen)
- `%LOCALAPPDATA%\GWR-Tools\imgui.ini`: Fensterpositionen im Spiel
- `%LOCALAPPDATA%\GWR-Tools\logs\`: `launcher.log`, `core-<pid>.log`
- **Portabel**: Eine leere Datei `portable` neben `GWR-Tools.exe` legt alles in `settings\` neben die Exe.

## Bauen

Voraussetzung: Visual Studio 2026 oder 2022 (bzw. Build Tools) mit „Desktopentwicklung mit C++“. CMake ist dort enthalten. Abhängigkeiten lädt CMake beim ersten Konfigurieren selbst.

Am einfachsten: `Build.bat` im Projektordner doppelklicken. Oder in PowerShell:

```powershell
.\scripts\build.ps1
```

Das konfiguriert, baut (Release), führt die Tests aus und legt `dist\GWR-Tools\` sowie `dist\GWR-Tools.zip` an. Von Hand:

```powershell
cmake --preset vs2026
```

```powershell
cmake --build build/vs2026 --config Release
```

```powershell
.\build\vs2026\tests\gwr_tests.exe
```

Ausgabe in `build\vs2026\bin\`: `GWR-Tools.exe`, `gwr_core.dll`, `gwca.dll`, `plugins\healbot\`.

## Eigenes Plugin

Ein Plugin ist ein Ordner unter `plugins\` mit einer `plugin.json` und einer 32-Bit-DLL:

```json
{ "id": "my_plugin", "name": "My Plugin", "description": "…", "icon": "star",
  "category": "widget", "tags": ["demo"], "dll": "my_plugin.dll", "gameplay": false }
```

```cpp
#include <gwr/sdk/Widget.h>

struct MySettings { int counter = 0; };

class MyPlugin final : public gwr::sdk::ModuleBase<MySettings> {
public:
    MyPlugin() : ModuleBase("my_plugin") {}
    void __cdecl Draw(bool* visible) override {
        if (!*visible) return;
        if (gwr::sdk::BeginWidget("My Plugin", ImVec2(200, 200))) ImGui::Text("%d", settings_.counter);
        gwr::sdk::EndWidget();
    }
    void __cdecl DrawSettings() override {
        if (ImGui::Button("+1")) { ++settings_.counter; RequestSave(); }
    }
};

GWR_EXPORT_PLUGIN(MyPlugin)
```

Einstellungen werden automatisch als JSON gespeichert (Reflection über glaze, die Struktur darf nicht in einem anonymen Namespace stehen). `plugins/healbot/CMakeLists.txt` dient als Vorlage. Plugins müssen mit derselben Dear-ImGui-Version gebaut sein wie der Kern; sonst lehnt der Kern sie mit einer Meldung auf der Kachel ab.

Verfügbare Icon-Namen: `clock timer heart ruler stopwatch notes info puzzle heal gear search close pin power eye eye-off lock unlock grid play pause stop plus minus inject folder refresh check star bar alert user save trash`.

## Hinweise

- **Nicht zusammen mit GWToolbox++** im selben Client verwenden: beide hängen sich in dieselben Spielfunktionen. GWR Tools erkennt das und startet dann nicht.
- Unterstützt wird der **DirectX-9-Renderer** von Guild Wars. Läuft der Client mit OpenGL ES, meldet GWR Tools das und beendet sich.
- Läuft Guild Wars als Administrator, muss auch `GWR-Tools.exe` als Administrator laufen.
- Eine Spiel-Aktualisierung kann ein neues `gwca.dll` erfordern: `.\scripts\update-gwca.ps1`, danach neu bauen.
- Automatisierung ist laut ArenaNet-Regeln nicht erlaubt. Healbot und Bonds führen pro Klick genau eine Aktion aus. Pcons benutzt Verbrauchsgüter selbstständig, genau wie in GWToolbox; ob du das nutzt, entscheidest du. Healbot, Bonds, Pcons und Hotkeys pausieren in PvP, auf Ladebildschirmen und in der Charakterauswahl.
- **Online-Dienste**: Target Info ruft `wiki.guildwars.com` ab (nur der englische Name des Ziels), die World Map ebenso beim Überfahren eines Elite-Bosses (nur dessen Name; abschaltbar), Trade verbindet sich mit `kamadan.gwtoolbox.com` und Market mit `gwmarket.net`. Es werden keine Charakter- oder Kontodaten gesendet. Die Protokolle sind mit `gwr_tests.exe "[.network]"` gegen die Live-Server prüfbar.
- **World Map – Aufdecken** ändert wie GWToolbox zwei Stellen im Spielcode (ein Sprung, eine Umleitung). Wird die Option oder das Modul abgeschaltet, stellt GWR Tools den Originalcode wieder her. Findet es die Stellen in einer neuen Spielversion nicht, bleibt die Option einfach wirkungslos.

## Lizenz und Dank

GWCA und die Grundideen stammen von [GWToolbox++](https://github.com/gwdevhub/GWToolboxpp) (MIT, © Guild Wars Dev Hub). Dear ImGui (MIT), glaze (MIT), Catch2 (BSL-1.0).
