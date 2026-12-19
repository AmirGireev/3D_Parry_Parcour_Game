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
100 %. Treffer = 1 Schaden, dann zurück zum Spieler (Hinflug immer 2000; Rückflug zufällig im Bereich 1900–2700 / 3200–4000 / 4500–5500 je nach Treffer 1/2/3, alle 0,12–0,3 s ein neuer Wert, weich angeglichen; kein Start-Schub und keine Wartezeit; Orb NS_PingPongOrb mit Eigenrotation, ohne Bogen).
Mit Parry zurückschlagen (Parry-Fenster offen, Ball in 220): keine Ladung,
keine Zeitlupe, kein Counter. Max. 4 Treffer. Nicht pariert → verschwindet.
Steht man beim Drücken näher als 350 am Gegner: stattdessen Counter-Dash
mit Ladung (2 Schaden, kein Power-up, keine Kette danach, gibt 1 Leben zurück: FinishCounterDash ruft HealOne und schließt das Kettenfenster; das ist die einzige Heilung im Spiel).
* Power-up: Kommt man während eines normalen Dashs (Shift) einem Gegner
näher als PowerDashHitRadius (180) und lag der Dash-Start mindestens
PowerDashMinDistance (300) von ihm entfernt → 7,5 s (PowerDuration) +2 Schaden auf den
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
* Lebensanzeigen sind eine durchgehende Sue-Leiste (WBP_SegmentBar im Modus bLifeStyle, Assets in _Game/UI/SueBar) mit dünnen weißen Strichen pro Leben (WBP_BarCell) und bei niedrigem Leben (≤ 40 %) blinkt die grüne Leiste selbst zwischen Grün und Rot (Tick in WBP_SegmentBar, BaseColor/ApplyColor). Verlorenes Leben leuchtet dunkelorange nach (DelayColor/NoiseDelayColor in M_Statusbar). Strichbreite = 1 Pixel (1 / Viewport-Skalierung in WBP_BarCell). Der Rahmen um die Leiste (PowerFrame) ist nur 1 dick. Die Ladungen sind zwei Mana-Kugeln (WBP_ManaOrb, Material M_ManaOrb, HUD-Funktion UpdateOrbs; halbe Ladung = halb gefüllt), kein ChargeSegments mehr. Die Spieler-Leiste (252×22: Größe 36 gibt die Breite, der feste PowerFrame-Slot 256×22 die Höhe; Dividers in WBP_SegmentBar dafür vertikal auf Fill) sitzt im dünnen, verzierten Goldrahmen HealthFrameImg (Slot 21/9, 320×80, zOrder 1 = liegt über der Leiste, die dunklen Enden verdecken ihre Ecken; T_HPFrame_Filigree und für das Power-up T_HPFrame_FiligreePower, selbst gebaut, _Game/UI/FantasyKit; der alte T_HPFrame_Ornate liegt ungenutzt daneben); der Rahmen nutzt das UI-Material M_FrameGlow (zwei Texturen + Vertex-Color-Flag: Tönung (1,1,0) = Power-up → Material wechselt auf die dickere, gelb leuchtende Textur, WBP_HUD.Tick setzt die Tönung; Tönung über 1 wird von Slate abgeschnitten, deshalb per Material), PowerFrame ist nur noch durchsichtiger Halter. Zeigt ein Gegner seine Leiste (ApplyLockHealthTarget), setzt SyncHealthBar LastMax auf 0, damit die Leiste sofort den echten Wert zeigt statt von einem alten Wert zu animieren. WBP_SegmentBar.SetValue tut im Lebensleisten-Modus nichts, solange das Material der Sue-Leiste (FillBar_MID) noch nicht existiert (frisch angelegtes Widget), und versucht es im nächsten Frame erneut; sonst ging der erste Wert verloren und die Leiste blieb voll. Die Leisten haben dezenten Glanz/Schimmer (Custom-Node am Emissive von M_Statusbar). Gegner-Leisten (Größe 14) haben über SetEnemyLook einen dunklen Rahmen mit rotem Rand (EnemyFrame in WBP_SegmentBar). In WBP_ManaOrb muss die SizeBox bOverride_Width/HeightOverride an haben. SetValue(Current, Max, …) ist unverändert.
* Lebensanzeige (WBP_Segment, nur noch Ladungs-Vierecke): Ghost-Border zeigt verlorene Vierecke kurz
aufgehellt und blendet sie aus (Nachzieh-Effekt).
* Parry-Fenster: bIsParrying 0,2 s (ParryWindow, EndShortParry per Timer; gilt für Projektile, Ball, Anim). Die ParryZone bleibt 0,25 s offen (ParryWindowMelee) und parriert in den letzten 0,05 s nur Nahkampf-Hitboxen. Parry: 0,75 s Zeitlupe (Faktor 0,2), Counter-Dash beendet sie sofort.
Ein Druck pariert genau einen Treffer (Schlag, Projektil oder Ball): jeder
erfolgreiche Parry ruft ConsumeParry (C++), das das Parry-Fenster schließt
und die Figur (nicht die Kamera) zum Angreifer dreht.
* Kantengriff (C++-Komponente MoveExtras/HeroMovementExtras am Hero): im Fall
gerade Kante vor sich packen (Kapselmitte 144 unter Kante), A/D hangeln
nur entlang gerader Kanten (keine Ecken), Sprung = hochklettern
(HangToCrouch → CrouchToStand), GrabTime (Greif-Animation, erst danach ist Hochziehen möglich) 0,15 s im BP_PlayerHero (C++-Standard 0,4); die Greif-Animation läuft entsprechend schneller, S = loslassen.
* Counter-Dash fliegt in 3D auf einen Punkt fast ganz unten am Ziel: Fußhöhe
des Ziels + eigene halbe Kapselhöhe + CounterAimOffset (10), so bleibt man
auf Bodenhöhe des Gegners (ohne Kapsel z. B. Turm: Mitte der
Kollisions-Bounds) und fliegt 250 darüber hinaus. Das Ziel bekommt am Ende des
Counter-Dashs garantiert Schaden, falls die Berührung ausgefallen ist.
* Bewegung: Sprung und Dash in Eingaberichtung, Coyote-Time 0,18 s (Variable CoyoteTime im Hero; Sprung im Fenster = normaler erster Sprung mit Luftsprung danach, später Sprung = Luftsprung mit Salto),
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
zeigt 0,5 s vor dem Angriff eine Warnung über dem Kopf (WBP\_AttackWarning
als Widget-Komponente AttackWarning, DrawSize 120×120): kleine dunkle Scheibe (33) mit rotem
Rand, rotes Leuchten dahinter und ein Ring (56), der in 0,5 s auf die
Scheibe schrumpft (trifft sie genau beim Angriff), Pop-in und Pochen, kein „!“ mehr. Die
Animation läuft im Widget (Elapsed, Reset in Event Construct, Tick mit
Zeitdilatation), weil das Widget beim Einblenden neu konstruiert wird.
PlayTelegraph = dieses Symbol. Neue Gegner müssen das ebenfalls haben.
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
* Kein roter Aufblitz mehr beim Nahkämpfer (FlashRed-Aufrufe aus StartAttack
entfernt, die Delays blieben; FlashRed/EndFlash/SaveOverlayIfNotFlash in
BP\_EnemyBase und M\_HitFlash sind ungenutzt). Overlay-Materialien brauchen
„Used with Skeletal Mesh“.
* Neue Gegner (Bull, Golem …) erben von BP\_AmirEnemyBase (\_Game/Enemies/AmirEnemys,
Kind des Original-BP\_EnemyBase, damit die Casts im Helden greifen; alte Gegner
bleiben unberührt). Dort: bIsAttacking, MaxHealth (Standard 4, BeginPlay setzt es
nach dem Original-ApplyStartHealth; BeginPlay wiederholt dafür die Original-Schritte
Timer UpdateTarget/IgnoreCamera/ApplyStartHealth, weil sich der Eltern-Aufruf per
Werkzeug nicht einfügen ließ), EndAttack (Hitbox aus, bIsAttacking/bHitDealt zurück,
ruft Dispatcher OnAttackFinished). Anim-Notifies statt Delay: AN\_AttackWarning
(ruft PlayTelegraph) und Notify-State ANS\_AttackHitbox (Begin = HitboxOn, End =
HitboxOff), beide in AmirEnemys, wirken auf jeden Besitzer vom Typ BP\_EnemyBase.
Warnung bleibt 0,5 s lang, unabhängig von der Abspielrate.
Angriffe als Daten: DA\_AttackData (PrimaryDataAsset-Blueprint in AmirEnemys; Felder
AttackMontage, Parts, PlayRate, MinRange, MaxRange, Cooldown, Weight, Damage). Der Gegner
hat die Liste Attacks. PickAttack(Distance) wählt nach Abstand, Cooldown (AttackReadyTimes)
und Gewicht, nie zweimal derselbe Angriff hintereinander (nur wenn sonst keiner passt).
TryAttack(Target) misst den Abstand per Vektorlänge, wählt und startet per
StartAttackIndex (setzt bIsAttacking, BeginAttack(Parts), AttackDamage, spielt die Montage;
Timer AttackMontageEnd ruft nach der Montagelänge EndAttack). Stagger: WatchStagger (Timer
0,05 s) bricht bei bIsStaggered + bIsAttacking die Angriffs-Montage ab und ruft EndAttack
(OnParried selbst ist im Original ein Custom Event und lässt sich im Kind nicht überschreiben);
StaggerTime wird bei BeginPlay auf die Länge von StaggerMontage gesetzt.
BP\_AmirEnemyBase ruft am Ende von BeginPlay den leeren Event OnBeginPlayHook auf; Kinder
hängen dort ihren Start ein (BeginPlay selbst nicht überschreiben, der Eltern-Aufruf fehlt dort).
AIC\_Enemy aus AmirEnemys startet keinen Behavior Tree mehr. Der frühere Test-Gegner BP\_TestEnemy
samt Test-Angriffen und -Montagen ist entfernt.
KI der neuen Gegner (BP\_AmirEnemyBase, statt Behavior Tree, weil sich BTs per Werkzeug nicht anlegen
lassen): Timer AIThink alle 0,1 s. Spieler im DetectRadius → bAggro, erst ab Abstand 3000 weg (alle Amir-Gegner, auch BP_AmirRangedBase). Ohne Aggro ruft AIThink Wander auf: Gegner läuft in Abständen von 2–5 s (30 % Stehenbleiben) zu Zufallspunkten im WanderRadius (400) um HomeLocation, die beim ersten Wander-Aufruf gespeichert wird (bHomeSet), mit WalkSpeed; nach Aggro-Verlust läuft er so zurück. Die alten Gegner (BP_EnemyBase mit Behavior Tree, Turm) sind unverändert (1,5 × Radius, kein Umherlaufen). Abbruch:
bei Tod, Stagger, Angriff oder Treffer-Reaktion bleibt der Gegner stehen. Weit weg (> RunDistance 900)
Gehen (WalkSpeed 250), dazwischen Rennen (RunSpeed 650), bis AttackReach (Standard 450 = AttackDistance) zuerst TryAttack (Funktion AIMove übernimmt Gehen/Rennen/Umkreisen), sonst
Umkreisen (Richtung wechselt alle 1–3 s). Rückzug nur mit bRanged (unter RetreatDistance).
Nach jedem Angriff (EndAttack) Pause von 0,5–1,5 s zufällig (NextAttackTime, TryAttack gibt
vorher false, die KI umkreist dann). LaunchAttack verkettet alle Abschnitte der Montage zur Laufzeit
(MontageSetNextSection), weil die kopierten Montagen nicht verkettet sind. Warnung: genau einmal pro Angriff, 0,5 s bevor der Angriff beginnt (Zeichen „gleich fängt er an“,
nicht „gleich Schaden“, auch nicht zwischen Combo-Treffern). StartAttackIndex setzt bIsAttacking,
ruft PlayTelegraph und startet per Timer LaunchAttack nach 0,5 s: dort LockFacing, BeginAttack und die
Montage. Fokus (SetFocus) auf den Spieler bis zum Ende der Warnung (LockFacing), dann
bleibt die Richtung bis EndAttack. AN\_AttackWarning wird in Montagen nicht mehr gesetzt. Treffer-Reaktion: AC\_Health.OnHealthChanged → OnHealthChangedAmir →
HitReact (nicht bei Tod, Stagger, Cooldown HitReactCooldown 0,8 s; nicht bei bBoss; nicht während
eines Angriffs bei bSuperArmor, Standard an). Montage nach Richtung aus den Listen
HitFront/Back/Left/RightMontages (leer = keine Animation, Front als Ersatz). Tod: BeginPlay löst die
Original-Bindung OnDeath → HandleDeath und bindet DeathHandler: Hitbox/Timer/KI/Kollision aus,
zufällige Montage aus DeathMontages, 0,3 s vor Ende eingefroren (PauseAnims), Mesh-Kollision aus,
Unpossess, nach CorpseLifetime (4 s) zerstört; ohne Montage wie früher Ragdoll. Neue Gegner füllen
die Montage-Listen und AttackDistance/RunDistance selbst. Angriffs-Montagen bekommen auf der Spur
„AmirAttack“ die Notifies ANS\_AttackHitbox (Fenster um den Treffer, ca. 0,15 s; keine Warn-Notifies).
Montagen selbst lassen sich per Werkzeug nicht anlegen (Skelett/Länge nicht setzbar, Fabrik nicht
erzeugbar): der Nutzer erstellt sie per Rechtsklick → Create AnimMontage (Ordner AmirEnemys/Bull).
Die Notifies werden per Werkzeug gesetzt: Blueprint-Funktionsbibliothek
AnimationBlueprintLibrary (AddAnimationNotifyEvent/-StateEvent) in einem temporären Actor-Blueprint,
dessen Konstruktionsskript beim Platzieren läuft (Skript läuft mehrfach pro Platzieren: erst per
Name entfernen, dann hinzufügen); danach Montage per set_properties (rateScale) als geändert
markieren und gezielt speichern, sonst schreibt save_assets sie nicht. Die alten Notifies
(AN\_AttackDamage usw.) bleiben, sie wirken nur auf die alten Gegnerklassen.
Bull-Vorarbeit: Montagen in AmirEnemys/Bull (AM\_Bull\_*), Hitbox-Fenster gesetzt (ComboA 0,44/1,26, Attack3 0,43, Attack5 0,48/0,95/1,31 plus AN\_ShootProjectile bei 1,96 = 4. Treffer). Sprungangriff: DA_Attack_Bull_Jump (bLeap, eine Montage Anim_SciFi_Beast06_Jumpattack, LeapTakeoffTime 0,667 / LeapAirTime 0,467 / HitTime 1,51 in Montage-Sekunden bei Tempo 1, LeapStartRate 0,95 bis zum Absprung, danach PlayRate 0,75, LeapHeight 140, LeapAirTime 0,3 + LeapLandTime 1,133 (Absprung springt in der Montage auf LandTime − AirTime), ImpactFX NS_Free_Spells_Shockwave (LandImpact beim Schadensmoment, ImpactScale 1 → Scale_All, ImpactForward 200), LeapLandRate 1,1 (Montagerate ab Landeteil; der Landeteil beginnt (HitTime − LeapLandTime)/LandRate vor der Ankunft, Schaden + Impact bei Ankunft, Flugdauer ≈ 0,44 s); Flug per Timer LeapStep (Interpolation, Modus Flying, am Ende LeapStop = Walking; Enum-Pins per set_pin_value setzen, DSL ignoriert sie) statt LaunchCharacter; Reichweite 900–1500 (LeapSpeed 1700: Flugdauer = Strecke/LeapSpeed, mindestens 0,44 s, Bogenhöhe wächst ab Strecke 700), Cooldown 6; StartLeap/LeapTakeoff/EventOnLanded in BP_AmirEnemyBase; AIThink ruft TryAttack ab AttackReach, Bull 1500; AIMove: Gehen über RunDistance 900, Rennen bis AttackDistance 300, darunter Umkreisen). ShootProjectile (BP\_AmirEnemyBase, ShotForward 150, ShotUp 100) schießt BP\_projectileBase auf den Spieler, aufgerufen vom Notify AN\_ShootProjectile. ABP\_Bull (Blendspace BS\_Bull\_Locomotion, Speed 0–650 → Slot DefaultSlot, Variable Speed im EventGraph, per FInterpTo mit Tempo 4 geglättet, damit Stehen/Gehen/Rennen weich ineinander übergehen) und Angriffsdaten DA\_Attack\_Bull\_ComboA (Parts 2) / Attack3 (Parts 1) / Attack5 (Parts 4) in AmirEnemys; BP\_Bull (AmirEnemys/Bull, Kind von BP\_AmirEnemyBase): Mesh SK\_SciFi\_Beast06\_Skin1 (Pack liegt in \_Game/Enemies/AmirEnemys/Bull/Looks), Kapsel 90 / 157,5, Mesh Yaw 270 Skalierung 1,5 Z −157,5, HealthBar Z 210, AttackWarning Z 255, Angriffs-PlayRate 0,45, StaggerTime 0,5, Pause nach Angriff AttackPauseMin/Max 1,5–3 s (Standard 0,5–1,5), Werte Walk 250 / Run 650 / RunDistance 900 / AttackDistance 300, MaxHealth 9. Geerbte Komponenten (HealthBar, AttackWarning, AttackHitbox) werden im Kind über den Pfad `BP_Bull_C:<Name>_GEN_VARIABLE` gesetzt, nie über den Eltern-Pfad. Bull-Projektil (startet am Socket „Mouth“ am Knochen Jaw von SK\_SciFi\_Beast06\_Skin1): BP\_BullFireball (Kind von BP\_projectileBase, Niagara NS\_Orb\_4\_Small aus Mayu's Orb VFX Collection in \_Game/VFX/MayuOrbs, InitialLifeSpan 0 = bleibt bis Parry oder Treffer); BP\_AmirEnemyBase.ShootProjectile spawnt ihn bei bFireballShot (an im Bull), sonst das normale Projektil.
* Stone Golem (BP_Golem in _Game/Enemies/AmirEnemys/Golem, Kind von BP_AmirEnemyBase, Kopie von BP_Bull ohne Sprung/Feuerball): nur Nahkampf, normaler Gegner (bBoss aus, bSuperArmor an), MaxHealth 5, Mesh SKM_StoneGolem Skalierung 1,25 (Kapsel 120 / 50, Mesh Z −119, HealthBar Z 164, AttackWarning Z 202, Hitbox unverändert 140 / 180×165×165, ShieldFX 2,66 (Material jetzt MI_BarrierShader_02 aus dem Barrier-Shader-Paket; früher M_ShieldFX: Opacity = Fresnel × 0,08 + 0,003, sehr durchsichtig); alle Golem-Animationen (attack2–5, gethit1–3, death1–3, idle1, walkF, jogF) mit bEnableRootMotion + bForceRootLock (Lock RefPose) und ABP_Golem RootMotionMode IgnoreRootMotion, damit er an Ort bleibt (attack5 verschob die Wurzel um 386); Änderungen per AnimationBlueprintLibrary markieren die Assets nicht als geändert: danach rateScale ±0,001 setzen und die Sequenzen gezielt per save_assets mit Pfaden speichern, sonst gehen sie beim Editor-Neustart verloren; ABP_Golem: ShouldMove nur noch GroundSpeed > 3 (ohne Beschleunigungsprüfung, sonst blieb die Gehen/Rennen-Animation aus); Hammer/Schild/ShieldFX müssen Kollisionsprofil NoCollision und bCanEverAffectNavigation aus haben, sonst blockieren sie das Navigationsnetz und er läuft nicht; Werte setzen: ObjectTools.set_properties mit values als JSON-String, ShieldFX im Golem über BP_Golem_C:ShieldFX_GEN_VARIABLE; nach Vorlagen-Änderung Level-Golem neu platzieren), Hammer/Schild als Komponenten am Socket weapon_r/lSocket (Konstruktionsskript; Hammer Skalierung (1; 1,75; 1) = 1,75 mal so lang, damit man den Treffer besser sieht), Angriffe DA_Attack_Golem_Attack1–3 (Montage leer, Reichweite 0–350), AttackDistance/AttackReach 350. ABP_Golem (Kopie des Pack-ABP, ohne Control Rig, Blendspace BS_MM_WalkRun mit Golem-Clips idle1/walkF 250/jogF 650). Pack-Assets liegen in Golem/Looks (alle Animationen für die Montagen). Der Ordner /Game/StoneGolem ist gelöscht.
* Wut-Phase (BP_AmirEnemyBase): Variablen AttackSpeedMult (muss in jedem Kind-CDO auf 1 stehen, sonst 0 = Angriffe frieren), RageHealth (0 = aus) und RageSpeedMult; fällt die Gesundheit auf RageHealth oder darunter (OnHealthChangedAmir), wird AttackSpeedMult = RageSpeedMult und LaunchAttack spielt jede Angriffsmontage entsprechend schneller (Warnzeit 0,5 s bleibt). Golem: RageHealth 2, RageSpeedMult 1,75. Beim Auslösen (einmalig, RageActive) zusätzlich: RunSpeed = RageRunSpeed (850), RunDistance 100000 (nie Gehen, rennt aus jeder Entfernung bis zum Angriff), DetectRadius = RageDetectRadius (2500), AttackPauseMin/Max = RagePauseMin/Max (0,3/0,6) und der Schild kommt sofort zurück (SetShield true, Timer ShieldRegen gelöscht; bOn per set_pin_value setzen, DSL ignoriert den Wert). Hammer: BP_Golem.RageCheck (aus EventTick, Flag HammerRed) färbt die Schild-Blase rot (ShieldColor der ShieldFX = 1; 0,04; 0,02) und tauscht das Hammer-Material gegen MI_StoneGolem_WeaponRage (Parent M_StoneGolem_WeaponRage in Golem/Looks/Materials = Hammer-Material + pulsierendes rotes Emissive wie M_Katana: Time×2,5 → Sinus ×1,5 + 4, Farbe (1; 0,02; 0,01)).
* Golem-Angriffe und Schild (aktive Angriffe in BP_Golem.Attacks: attack2, attack3 und attack5 (attack5 = kurze Zwei-Treffer-Combo, Parts 2, MaxDuration 1,3, Treffer 0,35/0,85); attack4 ist aus der Liste entfernt, Assets bleiben liegen; attack3 Schaden bei 1,03): Montagen AS_StoneGolem_attack2–5/gethit1–3/death1–3 in Golem/Looks/Animations, DA_Attack_Golem_Attack2–5 (PlayRate attack2 0,66, attack3 0,54, attack4/5 0,3; Schadenszeitpunkte attack2 1,30, attack3 1,03, attack4 1,17/1,5, attack5 0,36/0,8/1,55/2,28; DA_AttackData.MaxDuration schneidet das Ende ab: BP_AmirEnemyBase.CheckAttackCut über WatchStagger, attack5 = 3,0; die Montage-Länge selbst lässt sich nicht kürzen, sequenceLength ist per Werkzeug nicht setzbar), Hitbox-Fenster 0,15 s um den Schadenszeitpunkt (Notify-Spur AmirAttack, per Editor-Utility-Actor-Konstruktionsskript mit AnimationBlueprintLibrary gesetzt, nur dort sichtbar). Schild: BP_AmirEnemyBase.bHasShield (Golem an) mit ShieldRegenTime 8; AC_Health.ShouldIgnore castet den Besitzer auf BP_AmirEnemyBase, bei bShieldUp wird der Schaden ignoriert und BreakShield aufgerufen (Schild aus, Timer ShieldRegen). ShieldFX (Kugel, M_ShieldFX, Skalierung 4,6 in der Basis) und blaue Lebensleiste (SetShieldTint, per Timer ShieldSync alle 0,2 s abgeglichen). Beim Golem-Animationsblueprint gilt die Palette-Falle: neue Variablen oder Funktionen eines BP erscheinen in find_node_types anderer BPs erst nach einer Weile (ungenutzte Variable AC_Health.bShieldActive bleibt).
* Fernkämpfer-Basis (BP_AmirRangedBase in _Game/Enemies/AmirEnemys): Kopie von BP_AmirEnemyBase (also Kind von BP_EnemyBase, eigenständig, kein Kind der Amir-Basis, damit AIThink/TryAttack frei umgeschrieben werden konnten; Leap-/Schild-Funktionen sind Altlast, Schild aus). KI: AIThink → AIMove: unter RetreatDistance (800) Flucht (bFleeing, Hysterese +300, FleeMove, Fokus bleibt auf dem Spieler), in der Ecke (StuckTime > 0,4) oder unter halber Fluchtdistanz trotzdem schießen; über ShootRangeMax (1800) oder ohne Sichtlinie (CanSeePlayer = Controller LineOfSightTo) heranlaufen; im Band TryAttack (StartShoot) sonst StrafeMove (StrafeDir/StrafeTimeLeft, Sidestep würfelt neu). Schuss: Warnung 0,5 s, per Timer FireShot BurstCount (2) Projektile im Abstand BurstInterval (0,35) auf einer Bahn (AimShot einmal, FireProjectile = BP_projectileBase mit Homing), BeginAttack(BurstCount) für den Combo-Parry; optionale Schuss-Animation über die Variable CurrentAttackMontage. Tod beim Fernkämpfer: DeathHandler friert 0,1 s nach Ende der Montage ein (bei Bull/Golem 0,3 s vor Ende), die Sparrow-Todesmontagen haben bEnableAutoBlendOut aus. Schreibfallen: PlayAnimMontage nur mit :AnimMontage, Spawn per Game|SpawnActorfromClass (:Class, :SpawnTransform, :CollisionHandlingOverride, :Owner), Vektor-Rechnen mit + und * statt vector+vector, nach einem IsValid-Block darf nichts mehr folgen, add_variable kennt keine Objekttypen (AnimMontage).
* Sparrow (BP_Sparrow in _Game/Enemies/AmirEnemys/Sparrow, Kind von BP_AmirRangedBase, Paragon Sparrow, Pack-Assets (Animationen, Skelett) direkt in Sparrow/Animations und Sparrow/Meshes, Skin Raven in Sparrow/Raven): Mesh Sparrow_Raven (Yaw 270, Z −88), Kapsel 42/88, HealthBar Z 135 / AttackWarning Z 180 per Konstruktionsskript (inherited Komponenten lassen sich im frischen Kind nicht über _GEN_VARIABLE setzen), ShotUp 40, Gehen/Rennen 300/600, MaxHealth 4. ABP_Sparrow (EventGraph: Speed per FInterpTo 4; AnimGraph: Blendspace BS_Sparrow_Locomotion idle 0 / Jog_Fwd 300 / Sprint_Fwd 600 → DefaultSlot). Zeitwerte der Schuss-Animation: BP_AmirRangedBase.AnimDelay (Montage startet so viele s nach Warnungsbeginn, Standard 0,01) und ShotDelay (erster Schuss so viele s nach Warnungsbeginn, Standard 0,5; zweiter Schuss danach BurstInterval); StartShoot plant PlayShootMontage und FireShot per Timer. Die Montagen (Schuss CurrentAttackMontage, Treffer-/Todeslisten) legt der Nutzer an. Schussvarianten (StartShoot würfelt: ChanceFast 0,3 / ChanceSlow 0,3 / Rest (40 %) Feuerpfeil; Variablen MontageFast/-Slow/-Fire und OffsetFast 0,03 / OffsetSlow 0,02 / OffsetFire 0,05 = Sekunden nach Montagestart, im BP_Sparrow gesetzt): ShootCycle spielt die Montage nach ShotDelay (0,5 s Warnung) CyclesLeft-mal hintereinander (Fast 3, Slow 2, Feuer 1; Länge aus dem Rückgabewert von PlayAnimMontage in CycleLen), pro Durchlauf plant ein Timer FireShot (AimShot + FireProjectile, jeder Schuss zielt neu), danach EndShoot (EndAttack + Sidestep); BeginAttack bekommt die Pfeilzahl. FireProjectile lädt die Klasse per String ProjPath: BP_SparrowArrow (Kind von BP_projectileBase; Komponente Shaft = echtes Pfeil-Mesh SM_Sparrow_Arrow (Skalierung 1,3 / 1,3 / 1,0, die Längsachse ist Z, ursprünglich 1,3 und damit ~23 % länger; Pitch 90, Material MI_ArrowMetal) plus Cascade-Komponente Trail (P_Sparrow_PrimaryAttack); geerbtes Mesh wird im BeginPlay des Kindes unsichtbar, Trefferkugel Radius 22 bei x 60, weil geerbte Komponenten im Kind nicht per Werkzeug setzbar sind) und BP_SparrowFireArrow (Kopie, Material MI_ArrowFire, Trail = P_Sparrow_UltArrow, Damage 2). Die Pfeil-Assets (Mesh, Partikel, Materialien, Texturen, 33 Stück) liegen in Sparrow/Pfeil; M_SparrowArrowBase und MI_Arrow* bleiben in Sparrow. Falle Skelettwechsel: Nach „Assign Skeleton“ am Mesh die generierten LODs im Mesh-Editor neu erzeugen (Asset Details → LOD Settings → Regenerate), Sparrow_Raven ist so gemacht (die T-Pose beim Laufen kam aber vom Blendspace, siehe Countess/Gideon). Skin: Raven (Paragon: Sparrow, Ordner Sparrow/Raven, Skin-Dateien in Raven/Heroes/Skins (Materials, Meshes, Textures), Original-Dateien in Raven/Heroes; Ordner im Dezember 2026 flachgezogen, Mesh Sparrow_Raven mit dem Skelett Sparrow_Skeleton aus Looks/Heroes/Sparrow/Meshes); vom alten Rogue-Skin in Looks werden nur noch Animations, Sparrow_Skeleton und Sparrow_Physics gebraucht. Credit: Epic „Paragon: Sparrow“. Montagen: Primary_Fire_Fast/Slow_Montage, R_Ability_Slow_Fire_Montage; Treffer HitReact_Fwd/Bwd/Left/Right, Tod Death_Fwd/Bwd, Stagger Stunned_Start. AnimDelay ist ungenutzt. Flug der Pfeile (im BeginPlay beider Pfeil-BPs, weil die geerbte ProjectileMovement im Kind nicht per Werkzeug setzbar ist): Homing aus, ProjectileGravityScale 0,1, Lebensdauer 3 s, Tempo pro Schuss zufällig 1500–2000 (AimShot würfelt ShotSpeed in BP_AmirRangedBase; FireProjectile setzt am gespawnten Pfeil MaxSpeed 2100 und per SetVelocityInLocalSpace die Geschwindigkeit; Elternwert 1000 gilt nicht mehr). AimShot hebt den Zielpunkt um die Fallkurve an (49 · (Abstand/ShotSpeed)²; bei geänderter Schwerkraft anpassen) und zielt auf die Position beim Schuss (kein Vorhalten), so weicht man seitwärts aus.
* Dämonenlord (BP_DemonLord in _Game/Enemies/AmirEnemys/DemonLord, Kopie von BP_Golem ohne Wut und Schild: RageHealth 0, bHasShield aus, Hammer/Schild/ShieldFX unsichtbar, Konstruktionsskript hängt sie noch an nicht vorhandene Sockets): Fab-Pack „DemonLord2“ (Leks) in DemonLord/Looks, Mesh SK_DemonLord2_C (mit Hammer; A = Körper, B = Körper + Rüstung), Skelett SKEL_DemonLord2_A_Skeleton, Kapsel 128/55, Mesh Z −128, Skalierung 1, MaxHealth 5. Angriffe DA_Attack_DemonLord_Attack1–3 (Pack-Montagen Anim_DemonLord2_Attack1–3_Montage, PlayRate 1, Reichweite 0–350), Treffer bei 1,00 / 1,09 / 1,00 s Montage-Zeit, Hitbox-Fenster 0,15 s darum (Notify-Spur AmirAttack). Alle Pack-Animationen OHNE Root-Lock und ohne Root-Motion (die Clips tragen echte Bewegung im root-Knochen, Z −10 bis −31; Root-Lock ließ ihn schweben und nahm Angriff 2 den Ausfallschritt; nie wieder einschalten). ABP_DemonLord und BS_DemonLord_Locomotion (Idle1 / Walk 250 / Run 650) in DemonLord sind Kopien von ABP_Golem/BS_MM_WalkRun mit getauschten Clips: das Ziel-Skelett bleibt intern Golem (per Werkzeug nicht änderbar), egal zur Laufzeit, weil nur Dämonenlord-Clips laufen. Nie wieder ABP_Golem am Dämonenlord (Golem-Clips per Knochenname übertragen = Figur sackt in sich zusammen). Knochen-Werte von Clips messen: EditorUtilityActor mit AnimationBlueprintLibrary GetBonePoseForTime + ComposeTransforms im Konstruktionsskript, kurz ins Level setzen, Log lesen, wieder löschen. Notify-Setzen: EditorUtilityActor (/Script/Blutility.EditorUtilityActor) als Blueprint, nur dort stehen die AnimationBlueprintLibrary-Knoten in der Palette.
* Countess, Gideon, Skelett-Gideon (Paragon-Packs von Epic, Ordner _Game/Enemies/AmirEnemys/Countess, Gideon, GideonSkeleton; alle gebrauchten Pack-Dateien dort in Animations/Meshes/Materials/Textures/FX; alter Countess-Skin gelöscht; die Pack-Ordner /Game/ParagonCountess und /Game/ParagonGideon enthalten nur noch Ungenutztes und können weg): BP_Countess (Nahkampf, Kopie von BP_DemonLord) trägt den Samurai-Skin SM_Countess_Shogun, 1,25× groß (Mesh Z −112,5, Kapsel 52,5/112,5, HealthBar Z 172,5, AttackWarning Z 229, Hitbox x 150 / 150×125×112,5, Reichweite 310). BP_Gideon (Magier-Fernkämpfer, Kopie von BP_Sparrow) und BP_GideonSkeleton (Kopie von BP_Gideon, Skin Gideon_Undertow, gleiches Skelett und ABP_Gideon) mit gleichen Werten. Countess und Gideon haben keine Stagger-Animation (StaggerMontage leer, StaggerTime 0,5). T-Pose beim Laufen (Sparrow, Countess, Gideon), Ursache gefunden: Werden Samples oder Achsen eines Blendspaces per Werkzeug (set_properties) geändert, berechnet die Engine die Laufzeitdaten (BlendSpaceData/GridSamples) NICHT neu, das macht nur das Blendspace-Editorfenster, und ohne Speichern nur im Speicher (darum ging es manchmal). Folge: leere oder alte Daten = T-Pose oder falscher Clip in bestimmten Geschwindigkeiten. Regel für jeden per Werkzeug geänderten Blendspace: OpenEditorForAsset, danach bInterpolateUsingGrid auf true und wieder auf false setzen (löst die Neuberechnung aus), gezielt speichern; die Datei muss danach BlendSpaceData (Triangles oder Segments) enthalten. Mit LODs hatte es nichts zu tun, forcedLodModel steht wieder auf 0. Texturen der drei: MaxTextureSize 2048, geteilte Global-Texturen 1024. Falle: Force-Delete von Pack-Dateien leert in schon geladenen Materialien die Verweise nur im Speicher; danach vor jedem Speichern/Verschieben dieser Materialien Editor neu starten.
* Checkpoints, Respawn, Tor (Ordner _Game/World): BP_Checkpoint (Kind von StaticMeshActor) prüft per Timer CheckNear (0,1 s), ob der Held näher als InteractRadius (260) ist, und ruft beim Betreten (Variable bInside, wieder frei beim Verlassen) automatisch UseCheckpoint auf, ohne Leertaste (Hero.NearCheckpoint ist ungenutzt, OnJumpPressed wieder nur Sprung): SetCheckpoint speichert Heldenposition und Kamera-Drehung (RespawnLocation, RespawnRot, bRespawnSet) und FullHeal füllt das Leben. Respawn (Hero-Funktion) teleportiert dorthin (ohne Checkpoint zum PlayerStart), setzt bei totem Helden Eingabe, Animationsmodus und Leben zurück. Kein Level-Neuladen mehr: Retry im WBP_DeathScreen (Event-Bindung im Construct) und Fall-Trigger (Level-Blueprint) rufen Respawn auf. BP_EnemyGate (Kind von StaticMeshActor) blockiert, solange ein lebender Gegner (Tag Enemy, nicht bIsDead) im ZoneRadius (3000) VOR dem Tor liegt (Gegenrichtung der Vorwärts-Achse des Tors, also Tor mit Yaw 0 für Weg in +X); danach Kollision aus und unsichtbar. Instanzen in Map/Checkpoints. Das Tor zeigt den Stylized Barrier Shader (Fab-Paket; die genutzten Materialien und Texturen liegen in _Game/VFX/StylizedBarrierShader, der Rest des Pakets nur lokal in /Game/StylizedBarrierShader, per .gitignore nicht im Git): Material MI_BarrierShader_26 (rot, durchsichtig, unlit, zweiseitig) als Override auf der Würfel-Komponente, in der Vorlage und im Level-Tor; Kollision BlockAll mit Objekttyp WorldStatic (BlockAllDynamic/WorldDynamic ließ den Dash durch, weil LaunchDash den Kapsel-Kanal WorldDynamic auf Overlap stellt; beim Tor-Level-Actor ObjectType und Profil einzeln setzen), also nicht durchlaufbar, bis alle Gegner davor besiegt sind. Der Checkpoint zeigt den Ritual-Stein (Fab „FREE Ritual Stone“ von LapaModels, CC-BY, Credit nötig; Assets in _Game/World/RitualStone (Mesh free_ritual_stone, Material, 3 Texturen; der Fab-Ordner ist weg), Mesh free_ritual_stone, KI-generiert markiert, 4K-Texturen): eigene Komponente Stone (Skalierung 2,5, Mesh-Pivot liegt etwa 2000 in X daneben, darum RelativeLocation −4998/−3,9/0; Fußpunkt des Meshes = Actor-Position, der Actor steht also auf Bodenhöhe, Skalierung 1). Die Wurzel StaticMeshComponent0 hat kein Mesh mehr. Hoher Lichtstrahl (Komponente Beam, Zylinder 0,8/0,8/30 = 80 breit, 3000 hoch, z 1500) mit Barrier-Shader MI_BarrierShader_50 (orange); UseCheckpoint setzt für Beam und Ring MI_CheckpointBarrierGreen (Kind von MI_BarrierShader_50, nur „Barrier Color“ 60/255/60, „Edge Color“ 30/155/30 und „Smoke Color“ 1/8/1,5 überschrieben; bei 10/155/30, 5/75/10 und 0,17/1/0,1 war Strahl und Ring im Spiel fast unsichtbar, der Rauch („Smoke Color“, beim Orange 5) trägt viel von der Sichtbarkeit, alles andere gleich, also derselbe Shader nur grün). Der Versuch mit dynamischer Instanz (CreateDynamicMaterialInstance + SetVectorParameterValueOnMaterials) färbte im Spiel nicht um; die Variante mit Wert-Knoten auf der dynamischen Instanz ließ sich per Werkzeug nicht verdrahten (DSL nimmt die falsche Überladung für Parameter-Collections); Boden-Ring (Ring, Radius 260, 10 hoch, z 10, also über dem Boden und nicht bündig mit ihm, weil ein flacher 4er-Ring von der Seite flackerte; ebenfalls _50; die frühere Glow-Scheibe M_SimpleGlow wirkte immer weiß, egal welche Farbe); Punktlicht (GlowLight, z 260, orange, nach Aktivierung grün). UseCheckpoint färbt Beam, Ring und Licht um (der Stein bleibt unverändert, sein Runen-Leuchten ist orange eingebacken); Beam und Ring haben NoCollision. Werte per Werkzeug auf bereits platzierten Level-Instanzen setzen nur das x-Feld von Strukturen, darum Instanzen neu aus dem Blueprint platziert (Checkpoint_1 bei 1900/0/0, Checkpoint_2 bei 7700/200/300, Skalierung 1). In neuen Blueprint-Graphen heißen Bool-Variablen im DSL ohne b (Variables|Default|GetInside). Jeder Checkpoint lässt sich nur einmal benutzen (bActive wird in UseCheckpoint gesetzt, danach tut er nichts mehr; der Strahl bleibt grün). Gegner-Respawn nach dem Tod (BP_EnemyRespawner in _Game/World, ein Actor im Level, Ordner Map): Register speichert 0,5 s nach Spielstart für jeden Gegner (Tag Enemy) Klassenpfad (String ClsPath, weil sich keine Klassen-Variable per Werkzeug anlegen lässt), Startposition (Xform), Referenz (Refs) und Flag Perm (bleibt tot). UseCheckpoint ruft MarkDead: tote oder zerstörte Gegner bekommen Perm = true und kommen nie wieder. Watch (Timer 0,1 s) erkennt, wenn Hero.bPlayerDead von true auf false springt (Retry), und ruft DoRespawn: RespawnAll zerstört alle Gegner ohne Perm und erzeugt sie neu an ihrer Startposition (Klasse per LoadClassAssetBlocking + CastToActorClass, weil SpawnActor sonst die Klassenpins nicht annimmt), ClearShots räumt BP_projectileBase und BP_PingPongBall weg, ResetGates ruft BP_EnemyGate.ResetGate (Tor schließt wieder, wenn ein lebender Gegner davor liegt). RespawnAll ruft nach dem Erzeugen zusätzlich Pawn.SpawnDefaultController auf, weil neu erzeugte Amir-Gegner trotz AutoPossessAI = PlacedInWorldOrSpawned ohne Controller blieben (Log: StopMovement mit leerem GetController) und dann stehenblieben; der Aufruf tut nichts, wenn schon ein Controller da ist. Ein Fall ohne Tod (Fall-Trigger) setzt die Gegner nicht zurück. AutoPossessAI steht deshalb bei BP_EnemyBase, BP_AmirEnemyBase, BP_AmirRangedBase, Bull, Golem und Sparrow auf PlacedInWorldOrSpawned (sonst hätten neu erzeugte Gegner keine KI).
* Alte Gegner entfernt (Dezember 2026): BP_Enemy_Melee, BP_Enemy_Ranged, BP_Turret samt Behavior-Tree-System (BT_Melee, BT_Ranged, BB_Enemy, BTT_MeleeAttack, AIC_Enemy, AIC_Ranged), Nahkämpfer-Animationen (ABP_Manny_Combat, AM_ChargedAttack, AM_ComboAttack, AN_AttackCombo/-Damage/-ChargedAttack, BPI_Attacker), die Level-Instanz des Fernkämpfers und die ungenutzten AIC_Enemy/BB_Enemy in AmirEnemys. Die älteren Absätze oben zu Behavior Tree, Turm, Nahkämpfer-Montagen und BTT_MeleeAttack beschreiben nur noch den früheren Stand. Es bleiben BP_EnemyBase (Elternklasse aller Gegner, nutzt weiter SKM_Manny_Simple/ABP_Unarmed, die jetzt in _Game/Enemies/Mannequins liegen; der Ordner _Game/Old ist gelÃ¶scht, das Touch-Interface des Helden liegt in _Game/Core/Touch) und die Amir-Gegner (Bull, Golem, Sparrow).
* Unparierbare Angriffe (aktuell nur DA_Attack_DemonLord_Attack2): Bool bUnparryable in BP_EnemyBase (Gegner, StartAttackIndex übernimmt es aus DA_AttackData.bUnparryable, EndAttack löscht es) und in BP_projectileBase (am Projektil setzen). Gesetzt: Treffer macht Schaden trotz Parry-Fenster (HandleAttackOverlap bzw. Projektil-Overlap mit OR), ParryHitbox/ParryZone-Projektilzweig im Helden rufen statt Parry nur UnparryableFeedback (ParryHitbox prüft bUnparryable VOR bHitDealt, damit der Sound immer kommt, und teilt danach selbst den Schaden aus, falls bHitDealt noch nicht gesetzt ist) (PlaySound2D SW_Parry_Unparryable aus _Game/Audio/Hero/Parry; Warnung: WBP_AttackWarning hat eine rote Gruppe NormalSet und eine violette Gruppe USet (Raute, Ring, Scheibe, Kreuz); SetUnparryable(bool) schaltet um, BP_AmirEnemyBase.UnparryWarn (aus StartAttackIndex nach PlayTelegraph) ruft es und startet bei bUnparryable den Timer UnparryBlink (0,06 s: Overlay-Material M_UnparryFlash aus _Game/VFX an/aus, nur BP_AmirEnemyBase-Kinder); UnparryBlinkStop nach 0,5 s). Dispatcher-Falle: Default|CallOnAttackFinished gibt es in BP_AmirEnemyBase und BP_AmirRangedBase, das DSL nimmt die falsche; Knoten per create_node mit declaring_class BP_AmirEnemyBase_C anlegen.
* Tutorial-Level L_DemonLordTutorial (_Game/Levels, nicht OFPA, Speichern per save_assets klappt): vier Arenen mit Tutorial-Dämonenlords (BP_DemonLordTutorial in _Game/Enemies/AmirEnemys/DemonLord/Tutorial, Kind von BP_DemonLord; Kinder _1–_4 mit festen Werten, weil BP_EnemyRespawner nur Klasse + Transform kennt). Schadensfilter: AC_Health.ShouldIgnore (Eingänge DamageCauser, Damage) castet den Besitzer auf BP_DemonLordTutorial und fragt AcceptDamage: Ball (BP_PingPongBall) = Art 2, Held = BP_PlayerHero.CounterKind (PrepareCounterDamage setzt 3 bei bCounterReady UND IsPowered, sonst 1; ChargeCounterDash setzt 4; Ketten behalten die Art), sonst 0. Judge vergleicht mit RequiredMechanic (1 Counter, 2 Ball, 3 Power-Counter, 4 Mana-Counter; Arena 1–4 = Mechanik 1, 2, 4, 3, also Power-Counter zuletzt), Ergebnis über Variable LastJudge (ein unreiner Funktionsaufruf als Wert wird sonst weggeschnitten); falsch = RejectFeedback (BP_HitFX „0“ + SW_Parry_Unparryable, LastRejectTime). Der Dämonenlord gibt keine Teil-Parrys, darum füllt RefillCharges (Timer 0,3 s) bei Mechanik 2/4 im RefillRange 2600 die Ladungen auf. BP_TutorialManager (_Game/World/Tutorial) legt WBP_TutorialObjective an (Ziel-Box oben rechts, CenterBox in der Mitte) und prüft per Timer Think (0,2 s): Arena = Held innerhalb ArenaHalf (1200) um ArenaCenters, Texte in GapObj/ArenaObj/ArenaTitle/WrongText (CDO), „Besiegt! Das Tor ist offen.“ einmal pro Arena (ClearedMask), Held unter KillZ (−600) → Respawn. Erklärungen kommen als Pausen-Popups in einer eigenen Box (PopRoot in WBP_TutorialObjective, mindestens 1000 breit: dunkler runder Kasten, Goldrand RimGold bzw. violett RimViolet bei Unparierbar, Titel/Linie/Text/Weiter-Zeile; Widget-Funktionen ShowPop und FadePop; die Mitte-Box CenterBox zeigt nur noch kurze Meldungen wie WrongText), jedes nur einmal (Flags Seen…, ArenaPop, GapPop): EventTick → CheckPop → FindPop/CheckLords. Popup(Msg, Mode) setzt die globale Zeitdilatation auf 0,0001 (kein SetGamePaused, damit der Tick und die Parry-/Counter-Eingaben weiterlaufen) und merkt sich den alten Wert (PrevDilation). Texte haben die Form „TITEL|Text“ (Popup trennt am |), kurz halten, jeder Satz in eigener Zeile, linksbündig; ArenaTitle = nur „TITEL|“, der Text kommt aus ArenaObj. Jedes Popup ist PopLock (1 s, Echtzeit) gesperrt: Held-Eingabe aus (DisableInput), Weiter-Zeile unsichtbar; danach setzt AnimPop PopReady, blendet die Zeile ein und gibt bei Mode 2/3 die Eingabe frei. AnimPop blendet auch ein (0,2 s) und aus (0,15 s), alles mit GetRealTimeSeconds. Mode 1 = Info: weiter mit Enter/Leertaste/X (Flanke per IsInputKeyDown, ContWasDown/PopFire). Mode 2 = Parry-Freeze (weiter bei neuem Tastendruck auf Parry, bIsParrying oder bCounterReady), Mode 3 = Counter-Freeze (weiter bei neuem Tastendruck auf Counter-Dash oder bIsCounterDash; startet nie während eines Dashs, weil CanCounterDash dann sperrt). Die Taste wird direkt gelesen (ActDown/ActWasDown/ActFire in CheckPop; bei geänderter Belegung in IMC_Default dort anpassen), damit kein Freeze am Heldenzustand hängen bleibt; Notausgang: nach PopEscape (4 s) gehen auch die Weiter-Tasten. Resume stellt die alte Dilatation nur wieder her, wenn sie noch eingefroren ist (< 0,001). Auslöser: erster Schaden (Health sinkt, LastHP/TmpOldHP), erstes Counter-Fenster (bCounterReady → Mode 3), erstes Mana (DodgeCharges·2+DodgeProgress steigt), erstes Power-up (IsPowered), Arena betreten (ArenaTitle + ArenaObj, ArenaPop), Lücken bei Held x > GapX 250/3600/7050 (GapText), Unparierbar (erster Dämonenlord mit bUnparryable = Warnung startet), Parry-Freeze (erster parierbarer Angriff, Abstand < 550, Parry nicht gesperrt (bParryLocked, sonst käme man aus dem Freeze nicht heraus), Montageposition 0,85–0,90 s, kurz vor dem Hitbox-Fenster). Texte in PopText (0 Leben, 1 Mana, 2 Unparierbar, 3 Parry, 4 Counter, 5 Power, 6 Weiter-Zeile Info, 7 ungenutzt, 8 Weiter-Zeile Parry, 9 Weiter-Zeile Counter). CheckInfo läuft noch, InfoX/InfoText sind leer. Tutorial-Dämonenlords: WalkSpeed 125 / RunSpeed 325 (halb so schnell wie BP_DemonLord; in der Basis und in _1–_4 einzeln gesetzt, weil die Kinder den Wert nicht übernehmen), AttackSpeedMult 0,6 (Hitbox-Notifies wandern mit, Warnung bleibt 0,5 s). Landekanten sind BP_NoGrabStrip (StaticMeshActor, BeginPlay: Visibility ignorieren), damit FindLedge an der Kante keine Wand findet; die Bodenplatte dahinter beginnt 120 weiter. Lücken (Höhe/Weite): 0/350, 230/450, 220/1200, 240/1250, berechnet aus den Heldenwerten (Einzelsprung max. 164 hoch; Doppelsprung allein schafft L3/L4 nicht). Neue Text-Setter im Widget: Widget|SetText(Text), nicht Widget|SetText.
* Level-Portal (BP_LevelPortal in _Game/World, Assets in _Game/World/Portal): Steinbogen mit Wasser-Barriere (Öffnung 300 × 560, Durchgang entlang der X-Achse). TargetLevel (Name) pro Instanz einstellbar, Standard L_ParkourTest. EventTick prüft die Heldenposition (±60 um die Fläche, kein Overlap, weil sonst die ParryZone auslösen könnte), dann Zeitfaktor 1, Eingabe aus, Schwarzblende, nach 0,4 s Travel → OpenLevel. Pfeiler und Bogen blocken über drei Box-Komponenten. Eine Instanz steht hinter Tor 4 im Tutorial.
* Tutorial-Optik und SuperGrid: Böden, Wände und Kanten in L_DemonLordTutorial nutzen MI_Tutorial_Start/Arena1–4/Wand/Kante (_Game/World/SuperGrid, Eltern M_SuperGrid_Default aus dem Fab-Paket „SuperGrid Starter Pack“ von ZeOrb, nur Parameter Color/PatternX/PatternY/GridBrigthness). Gelb = Sprungkante: Landekanten (BP_NoGrabStrip) und Absprung_1–4 (2 dicke Streifen, NoCollision). Der Rest des Pakets liegt nur lokal in /Game/SuperGrid (.gitignore). Checkpoint-Stein: BP_Checkpoint ignoriert im BeginPlay an der Komponente Stone den Visibility-Kanal, damit der Kantengriff (FindLedge) ihn nicht findet; Laufen blockiert er weiter.
* Gegner blockieren die Kamera nicht (BP\_EnemyBase IgnoreCamera bei BeginPlay:
alle Kollisionen ignorieren den Kamera-Kanal).
* Spielfigur: Fuchs-Krieger mit Mixamo-Rig (Mesh Meshy\_...\_remesh\_tri in
*Game/Art/Main/Anims, Mesh-Scale 94,7, Z −90, Yaw 270) und Mixamo-Clips
Anim\_Main*\* (Idle/Walk/Run/JumpStart/Fall/Land/DoubleJump/Dash/Parry) mit
C++-Animklasse MainHeroAnimInstance. Knochen: Mixamo-Namen (Hips, Spine,
LeftArm …); Code kann beide Namensschemata. SK\_Main = alte Meshy-Figur.
* Audio: Held = \_Game/Audio/Hero (Combat, Parry, Steps), Gegner = \_Game/Audio/Enemys/\<Name\> (Bull: Bloodflame\_A\_Charge vor dem Feuerball-Schuss: DA_AttackData.SoundAt/SoundSkip/SoundLength, Timer ScheduleFireSound → PlayFireSound (hängt den Sound per SpawnSoundAttached ans Mesh) → StopFireSound in BP_AmirEnemyBase; Bull-Attack5 SoundAt 1,51 (= 1 s vor dem Schuss bei 1,96), SoundSkip 0, SoundLength 0,9 s + 0,1 s Ausklang, endet genau mit dem Schuss). Unbenutzte Fab-Sound-Pakete: /Game/RPG\_Fantasy\_SFX und /Game/Free\_Sounds\_Pack.
* Ordner: VFX = \_Game/VFX, Grid-/Glow-Materialien = \_Game/Art/Prototype,
PlayerController = \_Game/Core/BP\_ThirdPersonPlayerController. Nichts in
\_Game darf auf Packages außerhalb von \_Game zeigen (C++ lädt Pfade fest:
SwordCombatTest, HeroLookAnimInstance – bei Verschiebungen mit anpassen).
* Dash bewegt die Figur im Flying-Modus (keine Sprung-/Landeanimation), ohne
Dash-Animation und ohne FOV-Änderung.
* Auto-Lock-On: Jeder Gegner (Tag Enemy), der Schaden bekommt und noch lebt, wird anvisiert, auch wenn man jemand anderen im Visier hat (AC_Health.LockOnIfEnemy nach OnHealthChanged; setzt BP_PlayerHero.AutoLock, damit SnapCameraToTarget die Kamera dabei nicht dreht). Das Plugin schaltet nie selbst um: Switch-Eingaben (Maus, Buttons, Thumbstick) sind aus BPC_UniversalLockOn entfernt, AllowTargetSwitching/EnableRetargeting in DA_LockOnSystemSettingsDefault aus. HealthBar und AttackWarning der Gegner haben Kollision NoCollision, sonst zählen sie in die Bounds und die Leiste wandert beim Anvisieren höher (neue Gegner genauso einstellen).
* Lock-On (Universal Lock-On, mittlere Maustaste) als Soft Lock: Ziel wird
nur markiert (Anzeige auf spine\_04) und ist Ziel des Counter-Dashs; Kamera
bleibt frei (allowTracking aus, Kamera-Steuerung Freecam). Im Lock-On
schaut die Figur zum Ziel und läuft seitwärts (Strafe-Clips Gehen/Rennen,
rückwärts = Laufclip rückwärts), sonst dreht sie in Laufrichtung. Beim Anvisieren dreht die Kamera einmal zum Ziel
(nur Yaw), danach ist sie wieder frei. Das Lock-On löst sich erst, wenn das
Ziel LockLostTime (1 s) lang nicht im Bild war (CheckLockView, per
ProjectWorldToScreen; LockViewAngle wird nicht mehr benutzt), 1 s (LockDeadTime) nach
dem Tod des Ziels (CheckLockDead, aus CheckLockView; kein neues Ziel), oder bei mehr als
3000 Abstand (Plugin). trackingRequiresLOS ist aus. Der Lock-On-Punkt ist orange
(Farbe in M_GradientCircle). Der Counter-Dash nach dem Parry fliegt nur zu
Zielen näher als CounterRange (3000): sonst Lock-On-Ziel übersprungen, dann
geparrter Gegner, sonst geradeaus.
Das anvisierte Ziel zeigt seine Lebensanzeige über dem Kopf (Widget-
Komponente HealthBar mit WBP\_SegmentBar; der Hero richtet sie zur
Laufzeit ein). Neue Gegner brauchen nur eine Widget-Komponente HealthBar
und AC\_Health.
* Controller: X = Springen, R1 = Parry, L1 = Dash, R2 = Counter-Dash,
L2 = Ping-Pong-Ball (Stand IMC_Default). In allen Texten im Spiel nur PS4-Namen, keine Xbox-Namen.
* Kamera: Arm 550, Socket-Offset Z 150, Kamera 10° nach unten geneigt, kein
Camera Lag.

## Map (L\_ParkourTest, Ordner „Map“ im Outliner)

Entlang +X: Spawn-Raum (−1200..1200, Boden 0, Wände 500 hoch, Ausgang vorne)
→ Weg mit Deckung und Fernkämpfer (x 3700) → Parkour 1 (Plattformen 50/150/
250, Balken) → Nahkämpfer-Plattform (x 7400..9400, Höhe 300) → Parkour 2
(400/500/600, Säule 700) → Boss-Arena (x 12200..15200, Höhe 650, Wände,
Turm als Boss-Platzhalter, Scale 2). Grau/Dunkel = Grid-Materialien aus \_Game/Art/Prototype.
Fall-Trigger (TriggerBox bei z −900) setzt den Helden per Respawn zum letzten Checkpoint (kein Level-Neuladen). Nach Umbauten:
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

