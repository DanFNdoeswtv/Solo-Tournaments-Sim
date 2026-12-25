Solo Cash Cup Simulation Package
================================

Contents
--------
- LawinServer\                  Full modified LawinServer backend (including node_modules)
- Asterx.dll                    Gameserver DLL (Release x64)
- AsterxClient-24.20.dll        Client overlay DLL (Release x64)

Quick start
-----------
1. Start the backend:
   cd LawinServer
   double-click start.bat  (or: node index.js)
   It listens on http://127.0.0.1:3551 (change in Config\config.ini if needed).

2. Deploy the DLLs into your game's binaries folder (same place as the existing
   Asterx DLLs):
   - Asterx.dll
   - AsterxClient-24.20.dll

3. Make sure LawinServer\Config\config.ini points the GameServer address/port at
   your Asterx gameserver (default 127.0.0.1:7777).

4. Launch the game, open Compete, and play Solo Cash Cup
   (Playlist_ShowdownAlt_Solo).

What is wired
-------------
- Matchmaking ticket records Playlist_ShowdownAlt_Solo and the account ID.
- Session response reports PLAYLISTNAME_s = Playlist_ShowdownAlt_Solo.
- Event ID:    epicgames_S24_SoloCashCup
- Window ID:   epicgames_S24_SoloCashCup_Window1
- Template ID: EventTemplate_S24_SoloCashCup
- Max matches: 10 per session.
- Eliminations: +2 points each, uncapped.
- Placement points (exact Round 1 table):
  1st 60, 2nd 53, 3rd 49, 4th 47, 5th 46, 6th 45, ... 49th 2, 50th 1.
- Persisted stats live in LawinServer\CashCup\points.json (created automatically).

Useful log lines
----------------
[CashCup] Matchmaking playlist=Playlist_ShowdownAlt_Solo
[CashCup] MatchEnd account=... placement=... elims=... +pts -> total=...
[CashCup] Synced download/events for account=...

Manual endpoint checks (PowerShell)
-----------------------------------
curl.exe http://127.0.0.1:3551/cashcup/api/queue-state
curl.exe http://127.0.0.1:3551/cashcup/api/points/<accountId>
curl.exe http://127.0.0.1:3551/api/v1/events/Fortnite/download/<accountId>

Test data
---------
No test accounts or points files are included; CashCup\points.json starts clean.

DLL SHA-256
-----------
592112E1B7ECE84A6E0D30049D5BA25C36AB7644EEA1F2E2113930FA5F470E6C  Asterx.dll
9D9957D2733EE2FDA05CC7643EA4DE9051BEDC47A40E5BEBE9C7FB35DFBF7DCA  AsterxClient-24.20.dll
If u would like to contact me abt any bugs dont bother cuz i dont know what std::cout does but if you REALLY want to contact me my discord is danfn1234

