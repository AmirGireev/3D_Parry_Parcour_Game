# Projekt: Parry-Dash-Game (Unreal Engine 5.8, Blueprint)

## Ziel

3D-Parry-Parkour-Spiel. Kern: Parry → kurze Zeitlupe → Counter-Dash
durch den Gegner. Ziel ist ein spielbarer Ausschnitt mit Parkour-Strecke,
kleinen Gegnern und Riesen-Boss. Spielgefühl ist wichtiger als Optik.

## Arbeitsweise

* Der Guide liegt im Ordner docs/ (docs/Parry-Dash-Game\_Entwicklungs-Guide.pdf).
Wir arbeiten strikt Step für Step. Ich nenne den Step, mach nur diesen,
nicht den nächsten.
* Geh nicht blind nach der PDF. Sie gibt nur die Richtung vor. Maßgeblich
ist, was ich dir sage.
* Setze den Step selbst über Unreal MCP im Editor um, statt ihn nur zu
beschreiben. 
* Der Guide ist der Plan, nicht heilig: Wenn in 5.8 ein Node, Menü oder
Wert anders heißt oder der Guide einen Fehler hat, löse es sinnvoll und
nenn mir die Abweichung in einer Zeile.
* Ist ein Schritt nur manuell möglich (externe Tools wie Meshy/Mixamo,
Asset-Download, Spielgefühl testen), sag mir genau, was ich tun soll.
* Nach jedem Step: Blueprints kompilieren, speichern, Output Log auf
Fehler prüfen,. Dann
PROGRESS.md aktualisieren und committen.
* Commit-Nachrichten sinnvoll schreiben: eine kurze, natürliche deutsche
Betreffzeile mit echten Umlauten (ä, ö, ü – nie ae/oe/ue), die sagt, was
sich im Spiel ändert (z. B. "Gegner-Basisklasse mit Hitbox und Stagger").
Nur wenn nötig ein paar kurze Stichpunkte darunter, ohne interne Namen
wie Funktions- oder Node-IDs. Keine Nummern, Kürzel oder "fix".
Nachricht per Datei mit UTF-8 übergeben (git commit -F), damit Umlaute
korrekt ankommen.
* Antworte kurz: was erledigt ist, was getestet wurde, was ich im Spiel
selbst prüfen soll.

## Eigene Mechaniken (nicht im Guide – nie durch einen Step überschreiben)

Wenn ein Guide-Step etwas davon ersetzen, entfernen oder anders lösen will,
erst nachfragen. Details und Werte stehen in PROGRESS.md.

* Zwei getrennte Dashes: Shift (IA\_Dash) = normaler Dash in Eingaberichtung,
0,75 s Cooldown, kein Schaden. Linksklick (IA\_CounterDash) = Counter-Dash,
nur nach Parry oder in der Ketten-Phase, ohne Cooldown.
* Keine Markierungen mehr (MarkZone, Outline, Heilung entfernt), kein
Ausweichen-für-Ladung mehr.
* Ladungen: Jeder grüne Parry (Teil-Parry) gibt eine halbe Ladung, 2 Hälften
= 1 Ladung, max. 2 (Variablen DodgeCharges/DodgeProgress). Anzeige: blaue
Vierecke unter der Lebensanzeige, halb transparent = halbe Ladung.
* Ping-Pong-Ball (E / L2, IA\_Ball, BP\_PingPongBall): kostet 1 Ladung, fliegt
zum anvisierten Gegner, sonst zum nächsten, und folgt Ziel bzw. Spieler zu
100 %. Treffer = 1 Schaden, dann zurück zum Spieler (1800 → 3200 → 5500).
Mit Parry zurückschlagen (Parry-Fenster offen, Ball in 220): keine Ladung,
keine Zeitlupe, kein Counter. Max. 4 Treffer. Nicht pariert → verschwindet.
Steht man beim Drücken näher als 350 am Gegner: stattdessen Counter-Dash
mit Ladung (2 Schaden, kein Power-up, keine Kette danach, gibt 1 Leben zurück: FinishCounterDash ruft HealOne und schließt das Kettenfenster; das ist die einzige Heilung im Spiel).
* Power-up: Kommt man während eines normalen Dashs (Shift) einem Gegner
näher als PowerDashHitRadius (180) und lag der Dash-Start mindestens
PowerDashMinDistance (300) von ihm entfernt → 4 s +2 Schaden auf den
nächsten Parry-Counter-Dash. Keine Lenkung auf den Gegner.
Rote Umrandung der Lebensanzeige (PowerFrame im HUD). Weg bei Treffer.
* Counter-Dash-Schaden 2 (ersetzt Guide-Wert 34 und Bonus aus Step 17).
Nahkämpfer und Fernkämpfer 4 Leben (BP\_EnemyBase setzt das bei BeginPlay),
Turm 10. Spieler 5 Leben, jeder gegnerische Treffer 1.
* Lebensanzeigen in Vierecken (WBP\_SegmentBar aus WBP\_Segment): Spieler grün
oben links (1 Viereck pro Leben), Gegner rot über dem Kopf.
* Gegner-Angriff im Behavior Tree: ein gemeinsamer Task (BTT\_MeleeAttack)
ruft je nach Gegnertyp StartAttack bzw. StartShoot auf. Fernkämpfer
schaut per Controller-Fokus immer zum Spieler.
* Kette: Nach jedem Counter-Dash kann man innerhalb von 1 s mit Linksklick
zum nächsten anderen Gegner in 3000 Reichweite (ChainRange = Lock-On-Reichweite, Abstand per Vektorlänge, nie GetDistanceTo mit offenem Pin) weiter-dashen, maximal 2 Ketten-Dashs hintereinander (ChainMax), aber nur zu
einem Gegner im Sichtkegel der Kamera (ChainConeAngle 35°, FindChainTarget
wählt jeden Frame den Gegner am nächsten an der Bildmitte, Lock-On-Ziel im
Kegel hat Vorrang; kein Gegner im Kegel = Klick tut nichts). Jeder Gegner
nur einmal pro Kette (Liste ChainHit, geleert bei neuem Parry-/Ball-Counter). Angekettete Counter-Dashs machen 1 Schaden.
* Ziel-Markierung (WBP_TargetMarker, Widget-Komponente TargetMarker, vom Hero
zur Laufzeit angelegt, UpdateTargetMarker): rote Raute mit dunklem Rand und gekreuzten Schwertern über dem Gegner, auf
den der Counter-Dash nach einem Parry fliegt (geparrter Gegner bzw. Lock-On-
Ziel), gelbe Raute über dem nächsten Kettenziel. Das Kettenziel zeigt im
offenen Kettenfenster seine Lebensanzeige (UpdateLockHealthBar). Am Ausgang
des Counter-Dashs steht ein halbtransparentes Vorschau-Afterimage
(UpdateExitPreview, PreviewGhost, Ausgang = Zielpunkt + 250).
Die Schwerter im Marker haben eine Spitze aus einem Dreieck-Bild (TipImg/TipImg2, Material M_UITip).
* Counter-Dash-Schutz: Während bIsCounterDash ignoriert AC_Health.HandleDamage (ShouldIgnore) jeden Schaden am Spieler. Die Landepunkt-Vorschau (PreviewGhost) bleibt auch während des Counter-Dashs sichtbar.
* Treffer-Animation: Sinkt AC_Health.Health des Helden, spielt MainHeroAnimInstance den Mixamo-Clip Anim_Main_HitReact („Stomach Hit“) als Oberkörper-Overlay.
* Treffer-Effekte (BP_HitFX in _Game/VFX): AC_Health.HandleDamage ruft vor dem
Abziehen SpawnHitFX auf. Schadenszahl (WBP_DamageNumber, Screen-Space, 0,6 s)
bei jedem Treffer, Slash (zwei Ellipsoide, M_SlashFX/MI_SlashRed) nur bei
Gegnern. Kein bleibender Schnitt am Gegner (noch offen).
* Lebensanzeigen sind eine durchgehende Sue-Leiste (WBP_SegmentBar im Modus bLifeStyle, Assets in _Game/UI/SueBar) mit dünnen weißen Strichen pro Leben (WBP_BarCell) und bei niedrigem Leben (≤ 40 %) blinkt die grüne Leiste selbst zwischen Grün und Rot (Tick in WBP_SegmentBar, BaseColor/ApplyColor). Verlorenes Leben leuchtet dunkelorange nach (DelayColor/NoiseDelayColor in M_Statusbar). Strichbreite = 1 Pixel (1 / Viewport-Skalierung in WBP_BarCell). Der Rahmen um die Leiste (PowerFrame) ist nur 1 dick. Die Ladungen sind zwei Mana-Kugeln (WBP_ManaOrb, Material M_ManaOrb, HUD-Funktion UpdateOrbs; halbe Ladung = halb gefüllt), kein ChargeSegments mehr. Die Spieler-Leiste (Größe 33) sitzt im Stein-Rahmen HealthFrameImg (285×47, T_HPFrame_Ornate, _Game/UI/FantasyKit); der Rahmen nutzt das UI-Material M_FrameGlow (Textur + Vertex-Color-Flag: Tönung (1,1,0) = Power-up → Material färbt kräftig gold, WBP_HUD.Tick setzt die Tönung; Tönung über 1 wird von Slate abgeschnitten, deshalb per Material), PowerFrame ist nur noch durchsichtiger Halter. Zeigt ein Gegner seine Leiste (ApplyLockHealthTarget), setzt SyncHealthBar LastMax auf 0, damit die Leiste sofort den echten Wert zeigt statt von einem alten Wert zu animieren. WBP_SegmentBar.SetValue tut im Lebensleisten-Modus nichts, solange das Material der Sue-Leiste (FillBar_MID) noch nicht existiert (frisch angelegtes Widget), und versucht es im nächsten Frame erneut; sonst ging der erste Wert verloren und die Leiste blieb voll. Die Leisten haben dezenten Glanz/Schimmer (Custom-Node am Emissive von M_Statusbar). Gegner-Leisten (Größe 14) haben über SetEnemyLook einen dunklen Rahmen mit rotem Rand (EnemyFrame in WBP_SegmentBar). In WBP_ManaOrb muss die SizeBox bOverride_Width/HeightOverride an haben. SetValue(Current, Max, …) ist unverändert.
* Lebensanzeige (WBP_Segment, nur noch Ladungs-Vierecke): Ghost-Border zeigt verlorene Vierecke kurz
aufgehellt und blendet sie aus (Nachzieh-Effekt).
* Parry: 0,75 s Zeitlupe (Faktor 0,2), Counter-Dash beendet sie sofort.
Ein Druck pariert genau einen Treffer (Schlag, Projektil oder Ball): jeder
erfolgreiche Parry ruft ConsumeParry (C++), das das Parry-Fenster schließt
und die Figur (nicht die Kamera) zum Angreifer dreht.
* Kantengriff (C++-Komponente MoveExtras/HeroMovementExtras am Hero): im Fall
gerade Kante vor sich packen (Kapselmitte 144 unter Kante), A/D hangeln
nur entlang gerader Kanten (keine Ecken), Sprung = hochklettern
(HangToCrouch → CrouchToStand), S = loslassen.
* Counter-Dash fliegt in 3D auf einen Punkt fast ganz unten am Ziel: Fußhöhe
des Ziels + eigene halbe Kapselhöhe + CounterAimOffset (10), so bleibt man
auf Bodenhöhe des Gegners (ohne Kapsel z. B. Turm: Mitte der
Kollisions-Bounds) und fliegt 250 darüber hinaus. Das Ziel bekommt am Ende des
Counter-Dashs garantiert Schaden, falls die Berührung ausgefallen ist.
* Bewegung: Sprung und Dash in Eingaberichtung, Coyote-Time 0,15 s (Variable CoyoteTime im Hero; Sprung im Fenster = normaler erster Sprung mit Luftsprung danach, später Sprung = Luftsprung mit Salto),
Laufen 900, Jump Z 1000, Gravity 2,8. Nach dem Dash bleibt Schwung
(80 % der Dash-Geschwindigkeit, max. +700 über Laufen) und baut sich weich
ab; Springen im/direkt nach dem Dash bricht ihn ab und behält den Schwung
in der Luft (Weitsprung). Am Sprunghöhepunkt (|Vz| < 250) Schwerkraft ×0,55,
beim Fallen ×1,15. Sprung-Puffer 0,12 s vor der Landung.
* Gegner-KI: Erkennungsradius statt Dauer-Verfolgung. BP\_EnemyBase prüft alle
0,25 s (UpdateTarget): Spieler im DetectRadius → TargetActor + Fokus,
weiter als 1,5 × Radius → Ziel gelöscht. Nahkämpfer 1500, Fernkämpfer 2200,
Turm schießt nur bis 2500. Fernkämpfer weicht unter RetreatDistance (900)
zurück und macht nach jedem Schuss einen Seitenschritt. Die KI-Controller
starten nur den Behavior Tree.
* Angriffs-Warnung: Jeder Gegner (BP\_EnemyBase, BP\_Turret und alle neuen)
zeigt 0,5 s vor dem Angriff ein rotes „!“ über dem Kopf (WBP\_AttackWarning
als Widget-Komponente AttackWarning). PlayTelegraph = dieses Symbol, kein
Aufblähen. Neue Gegner müssen das ebenfalls haben.
* Parry-Kugel (ParryVisual) ist im Spiel unsichtbar (Hidden in Game).
* Nahkämpfer nutzt ABP\_Manny\_Combat und greift zufällig mit Heavy Attack
(AM\_ChargedAttack, 1 Treffer) oder Combo (AM\_ComboAttack, 3 Treffer) aus
\_Game/Enemies/Anims an (ursprünglich aus Variant\_Combat). Fernkämpfer schießt zwei Projektile hintereinander auf
derselben Bahn (einmal zielen, gleicher Startpunkt), Projektile folgen dem
Spieler leicht (Homing 1200) und leben nur 3 s.
* Combo-Parry: Jeder Angriff hat eine Trefferzahl (Combo 3, Heavy 1,
Fernkämpfer-Salve 2, Turm 1). Jeder geparierte Treffer blockt nur; erst der
letzte geparierte Treffer löst Zeitlupe, Counter-Fenster und Stagger aus.
Trifft ein Teil der Combo den Spieler, gibt es für diesen Angriff keinen
Counter. Teil-Parry = grüne, kleine Funken, letzter Parry =
rote, größere Funken (ein Effekt NS_ParryBurst, Werte in BP_PlayerHero.SpawnParrySparkAt, Ort am Berührungspunkt).
* Nahkämpfer blitzt 0,1 s vor jedem Treffer rot auf (FlashRed in BP\_EnemyBase,
Overlay M\_HitFlash 0,15 s, vorheriges Overlay wie die Markierung bleibt
erhalten). In StartAttack steht vor jedem HitboxOn: Delay (alt − 0,1) →
FlashRed → Delay 0,1. Overlay-Materialien brauchen „Used with Skeletal Mesh“.
* Gegner blockieren die Kamera nicht (BP\_EnemyBase IgnoreCamera bei BeginPlay:
alle Kollisionen ignorieren den Kamera-Kanal).
* Spielfigur: Fuchs-Krieger mit Mixamo-Rig (Mesh Meshy\_...\_remesh\_tri in
*Game/Art/Main/Anims, Mesh-Scale 94,7, Z −90, Yaw 270) und Mixamo-Clips
Anim\_Main*\* (Idle/Walk/Run/JumpStart/Fall/Land/DoubleJump/Dash/Parry) mit
C++-Animklasse MainHeroAnimInstance. Knochen: Mixamo-Namen (Hips, Spine,
LeftArm …); Code kann beide Namensschemata. SK\_Main = alte Meshy-Figur.
* Ordner: VFX = \_Game/VFX, Grid-/Glow-Materialien = \_Game/Art/Prototype,
PlayerController = \_Game/Core/BP\_ThirdPersonPlayerController. Nichts in
\_Game darf auf Packages außerhalb von \_Game zeigen (C++ lädt Pfade fest:
SwordCombatTest, HeroLookAnimInstance – bei Verschiebungen mit anpassen).
* Dash bewegt die Figur im Flying-Modus (keine Sprung-/Landeanimation), ohne
Dash-Animation und ohne FOV-Änderung.
* Lock-On (Universal Lock-On, mittlere Maustaste) als Soft Lock: Ziel wird
nur markiert (Anzeige auf spine\_04) und ist Ziel des Counter-Dashs; Kamera
bleibt frei (allowTracking aus, Kamera-Steuerung Freecam). Im Lock-On
schaut die Figur zum Ziel und läuft seitwärts (Strafe-Clips Gehen/Rennen,
rückwärts = Laufclip rückwärts), sonst dreht sie in Laufrichtung. Beim Anvisieren dreht die Kamera einmal zum Ziel
(nur Yaw), danach ist sie wieder frei. Das Lock-On löst sich erst, wenn das
Ziel LockLostTime (1 s) lang nicht im Bild war (CheckLockView, per
ProjectWorldToScreen; LockViewAngle wird nicht mehr benutzt), oder bei mehr als
3000 Abstand (Plugin). trackingRequiresLOS ist aus. Der Lock-On-Punkt ist orange
(Farbe in M_GradientCircle). Der Counter-Dash nach dem Parry fliegt nur zu
Zielen näher als CounterRange (3000): sonst Lock-On-Ziel übersprungen, dann
geparrter Gegner, sonst geradeaus.
Das anvisierte Ziel zeigt seine Lebensanzeige über dem Kopf (Widget-
Komponente HealthBar mit WBP\_SegmentBar; der Hero richtet sie zur
Laufzeit ein). Neue Gegner brauchen nur eine Widget-Komponente HealthBar
und AC\_Health.
* Controller: X/A = Springen, L1 = Parry, R1 = Dash, R2 = Counter-Dash,
L2 = Ping-Pong-Ball.
* Kamera: Arm 550, Socket-Offset Z 150, Kamera 10° nach unten geneigt, kein
Camera Lag.

## Map (L\_ParkourTest, Ordner „Map“ im Outliner)

Entlang +X: Spawn-Raum (−1200..1200, Boden 0, Wände 500 hoch, Ausgang vorne)
→ Weg mit Deckung und Fernkämpfer (x 3700) → Parkour 1 (Plattformen 50/150/
250, Balken) → Nahkämpfer-Plattform (x 7400..9400, Höhe 300) → Parkour 2
(400/500/600, Säule 700) → Boss-Arena (x 12200..15200, Höhe 650, Wände,
Turm als Boss-Platzhalter, Scale 2). Grau/Dunkel = Grid-Materialien aus \_Game/Art/Prototype.
Fall-Trigger (TriggerBox bei z −900) lädt das Level neu. Nach Umbauten:
„RebuildNavigation“ und Level über File → Save Current Level speichern
(Speichern per MCP sichert die einzelnen Actor-Dateien nicht).

## Konventionen

* Ordner und Namenspräfixe exakt wie in Step 1 (*Game/..., BP*, ABP\_,
AM\_, AC\_, IA\_, IMC\_, WBP\_ ...).
* Assets nur über den Editor/MCP verschieben, umbenennen oder löschen.

## Tabu

* Keine Engine-Version ändern, keine Plugins oder Marketplace-Assets
ohne Rückfrage installieren.
* Nichts löschen, das nicht zum aktuellen Step gehört.
* Vor großen Änderungen speichern.

