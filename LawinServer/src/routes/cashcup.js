// Solo Cash Cup backend: queue tracking, persisted scoring and native tournament responses.
// Everything the gameserver, the client HUD and the native Compete tab read lives here.
const Express = require("express");
const express = Express.Router();
const fs = require("fs");
const path = require("path");

const EVENT_ID = "epicgames_S24_SoloCashCup";
const WINDOW_ID = "epicgames_S24_SoloCashCup_Window1";
const TEMPLATE_ID = "EventTemplate_S24_SoloCashCup";
const SCORING_ID = "S24_SoloCashCup_Scoring";
const LEADERBOARD_ID = "S24_SoloCashCup_Leaderboard";
const DISPLAY_DATA_ID = "lawinserver_cup";
const CASH_CUP_PLAYLIST = "Playlist_ShowdownAlt_Solo";
const LEGACY_SHOWDOWN_PLAYLIST = "Playlist_Showdown_Solo";
const MAX_MATCHES = 10;

// Tournament mode definitions: "solo_fncs" | "solo_cash_cup"
const TOURNAMENT_MODES = {
    solo_fncs: {
        id: "solo_fncs",
        label: "Solo FNCS",
        subtitle: "Championship Series (Purple / Gold)",
        maxMatches: 10,
        eliminationPoints: 2,
        pinScoreRequirement: 30,
        titleLine1: "Solo FNCS",
        titleLine2: "Championship Series",
        detailsDescription: "SOLO FNCS",
        flavorDescription: "2 pts per elimination | 30 pts Victory Royale | 10 matches max",
        theme: {
            primary: "#4C1D95",
            deep: "#2E1065",
            accent: "#F59E0B",
            gold: "#D4AF37",
            titleColor: "FFFFFF",
            primaryColor: "FFFFFF",
            secondaryColor: "2E1065",
            highlightColor: "F59E0B",
            backgroundTextColor: "2E1065",
            backgroundLeftColor: "4C1D95",
            backgroundRightColor: "2E1065",
            posterFadeColor: "2E1065",
            shadowColor: "1E0A45",
            baseColor: "FFFFFF"
        },
        assets: {
            loadingScreen: "http://127.0.0.1:3551/images/fncs_loading_screen.jpg",
            banner: "http://127.0.0.1:3551/images/fncs_banner.jpg"
        }
    },
    solo_cash_cup: {
        id: "solo_cash_cup",
        label: "Solo Cash Cup",
        subtitle: "60-Pt Stacked Win (Red / White)",
        maxMatches: 10,
        eliminationPoints: 2,
        pinScoreRequirement: 60,
        titleLine1: "Solo Cash Cup",
        titleLine2: "Solo",
        detailsDescription: "SOLO CASH CUP",
        flavorDescription: "2 pts per elimination (Uncapped) | 60 pts Victory Royale | 10 matches max",
        theme: {
            primary: "#DC2626",
            deep: "#B91C1C",
            accent: "#FFFFFF",
            gold: "#FFFFFF",
            titleColor: "FFFFFF",
            primaryColor: "FFFFFF",
            secondaryColor: "111111",
            highlightColor: "DC2626",
            backgroundTextColor: "111111",
            backgroundLeftColor: "DC2626",
            backgroundRightColor: "B91C1C",
            posterFadeColor: "B91C1C",
            shadowColor: "111111",
            baseColor: "FFFFFF"
        },
        assets: {
            loadingScreen: "http://127.0.0.1:3551/images/cashcup_red_banner.jpg",
            banner: "http://127.0.0.1:3551/images/cashcup_red_banner.jpg"
        }
    }
};

// Exact Solo FNCS placement table (index 0 = 1st place, index 49 = 50th place):
// 1st=30, 2nd=27, 3rd=25, 4th=23, 5th=21, 6-10=20..16, 11-15=15..11,
// 16th=10, 17-20=9, 21-25=8, 26-50=5, 51+=0.
const FNCS_PLACEMENT_POINTS = [
    30, 27, 25, 23, 21,
    20, 19, 18, 17, 16,
    15, 14, 13, 12, 11,
    10, 9, 9, 9, 9,
    8, 8, 8, 8, 8,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
    5, 5, 5, 5, 5
];

// Official Solo Cash Cup "60-Pt Stacked Win" placement table (index 0 = 1st, index 24 = 25th):
// 1st=60, 2nd=53, 3rd-5th=45, 6th-10th=35, 11th-15th=25, 16th-25th=15, 26+=0.
const CASH_CUP_PLACEMENT_POINTS = [
    60, 53,
    45, 45, 45,
    35, 35, 35, 35, 35,
    25, 25, 25, 25, 25,
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15
];

const PLACEMENT_POINTS = CASH_CUP_PLACEMENT_POINTS;
const MAX_PLACEMENT = 50;

const STORE_DIR = path.join(__dirname, "..", "..", "CashCup");
const STORE_PATH = path.join(STORE_DIR, "points.json");
const QUEUE_PATH = path.join(STORE_DIR, "queue.json");

function normalizeTournamentMode(mode) {
    const val = String(mode || "").trim().toLowerCase();
    if (val === "solo_fncs" || val === "fncs" || val === "championship")
        return "solo_fncs";
    return "solo_cash_cup";
}

function getTournamentConfig(modeOverride) {
    const id = modeOverride ? normalizeTournamentMode(modeOverride) : QueueState.tournamentMode;
    return TOURNAMENT_MODES[id] || TOURNAMENT_MODES.solo_cash_cup;
}

function activePlacementTable(modeOverride) {
    const id = modeOverride ? normalizeTournamentMode(modeOverride) : QueueState.tournamentMode;
    return id === "solo_fncs" ? FNCS_PLACEMENT_POINTS : CASH_CUP_PLACEMENT_POINTS;
}

function placementPointsFor(placement, modeOverride) {
    const place = Math.floor(Number(placement));
    const table = activePlacementTable(modeOverride);
    if (!Number.isFinite(place) || place < 1 || place > table.length)
        return 0;
    return table[place - 1];
}

function eliminationPointsFor(elims, modeOverride) {
    const count = Number(elims);
    if (!Number.isFinite(count) || count < 0)
        return 0;
    const cfg = getTournamentConfig(modeOverride);
    return Math.floor(count) * cfg.eliminationPoints;
}

function pointsForResult(placement, elims, modeOverride) {
    return placementPointsFor(placement, modeOverride) + eliminationPointsFor(elims, modeOverride);
}

function normalizeAccountId(value) {
    if (typeof value !== "string")
        return "";
    let id = value.trim().replace(/@prod$/i, "");
    try {
        id = decodeURIComponent(id);
    } catch (_) {}
    return /^[A-Za-z0-9_.\-]{1,128}$/.test(id) ? id : "";
}

function normalizePlaylist(raw) {
    if (raw === undefined || raw === null)
        return "";
    let value = String(Array.isArray(raw) ? raw[0] : raw).trim();
    if (!value)
        return "";
    try {
        value = decodeURIComponent(value);
    } catch (_) {}
    value = value.replace(/\\/g, "/").split("/").pop().split("?")[0];
    if (value.includes("."))
        value = value.split(".")[0];
    const lower = value.toLowerCase();
    if (lower.includes("showdownalt_solo") || lower.includes("showdown_solo"))
        return CASH_CUP_PLAYLIST;
    if (/^playlist_[a-z0-9_]+$/i.test(value))
        return value.replace(/^playlist_/i, "Playlist_");
    return value;
}

// ---------------------------------------------------------------------------
// Matchmaking queue state
// The ticket route records the playlist the Compete tab asked for; the native
// session route and the gameserver poll both read it back.
// ---------------------------------------------------------------------------
const QueueState = {
    playlist: "Playlist_DefaultSolo",
    accountId: "",
    tournamentMode: "solo_cash_cup",
    updatedAt: 0
};

function saveQueueState() {
    try {
        fs.mkdirSync(STORE_DIR, { recursive: true });
        fs.writeFileSync(QUEUE_PATH, JSON.stringify({
            playlist: QueueState.playlist,
            accountId: QueueState.accountId,
            tournamentMode: QueueState.tournamentMode,
            updatedAt: QueueState.updatedAt
        }, null, 2));
    } catch (_) {}
}

function loadQueueState() {
    try {
        const raw = JSON.parse(fs.readFileSync(QUEUE_PATH, "utf8").replace(/^\uFEFF/, ""));
        const playlist = normalizePlaylist(raw && raw.playlist);
        if (playlist)
            QueueState.playlist = playlist;
        const id = normalizeAccountId(raw && raw.accountId);
        if (id)
            QueueState.accountId = id;
        if (raw && raw.tournamentMode)
            QueueState.tournamentMode = normalizeTournamentMode(raw.tournamentMode);
        const updatedAt = Number(raw && raw.updatedAt);
        if (Number.isFinite(updatedAt) && updatedAt > 0)
            QueueState.updatedAt = updatedAt;
    } catch (_) {
        // First run: no queue.json yet, keep the arena default.
    }
}

loadQueueState();

function setTournamentMode(mode) {
    QueueState.tournamentMode = normalizeTournamentMode(mode);
    QueueState.updatedAt = Date.now();
    saveQueueState();
    finishAdminWrite();
    console.log("[Tournament] active mode -> " + QueueState.tournamentMode);
    return getQueueState();
}

function recordQueue(accountId, rawPlaylist) {
    const id = normalizeAccountId(accountId);
    if (id)
        QueueState.accountId = id;
    const playlist = normalizePlaylist(rawPlaylist);
    QueueState.playlist = playlist || "Playlist_DefaultSolo";
    QueueState.updatedAt = Date.now();
    saveQueueState();
    return getQueueState();
}

function setQueueMode(mode, accountId) {
    const value = String(mode || "").trim().toLowerCase();
    const cashCup = value === "tournament" || value === "cashcup" || value === "cash_cup" || value === "showdown";
    const id = normalizeAccountId(accountId);
    if (id)
        QueueState.accountId = id;
    QueueState.playlist = cashCup ? CASH_CUP_PLAYLIST : "Playlist_DefaultSolo";
    QueueState.updatedAt = Date.now();
    saveQueueState();
    return getQueueState();
}

function getQueueState() {
    const cfg = getTournamentConfig();
    return {
        playlist: QueueState.playlist,
        accountId: QueueState.accountId,
        isCashCup: QueueState.playlist === CASH_CUP_PLAYLIST,
        tournamentMode: cfg.id,
        tournamentLabel: cfg.label,
        updatedAt: QueueState.updatedAt
    };
}

function isCashCupPlaylist(playlist) {
    return normalizePlaylist(playlist) === CASH_CUP_PLAYLIST;
}

// ---------------------------------------------------------------------------
// Persisted points store (CashCup/points.json)
// ---------------------------------------------------------------------------
function emptyStore() {
    return {
        version: 1,
        eventId: EVENT_ID,
        eventWindowId: WINDOW_ID,
        maxMatches: MAX_MATCHES,
        updatedAt: null,
        accounts: {},
        leaderboard: []
    };
}

function blankAccount(accountId) {
    return {
        accountId,
        pointsEarned: 0,
        score: 0,
        eliminations: 0,
        gamesPlayed: 0,
        maxMatches: MAX_MATCHES,
        placements: [],
        placementHistory: [],
        matchIds: [],
        bestMatch: null,
        lastUpdated: null
    };
}

function loadStore() {
    try {
        if (!fs.existsSync(STORE_PATH))
            return emptyStore();
        const parsed = JSON.parse(fs.readFileSync(STORE_PATH, "utf8"));
        if (!parsed || typeof parsed !== "object" || typeof parsed.accounts !== "object")
            throw new Error("invalid points.json shape");
        const store = Object.assign(emptyStore(), parsed);
        store.accounts = parsed.accounts || {};
        store.leaderboard = Array.isArray(parsed.leaderboard) ? parsed.leaderboard : [];
        store.maxMatches = MAX_MATCHES;
        return store;
    } catch (err) {
        try {
            if (fs.existsSync(STORE_PATH)) {
                const backup = STORE_PATH + ".corrupt-" + Date.now();
                fs.copyFileSync(STORE_PATH, backup);
                console.log("[CashCup] points.json was unreadable, backed up to " + backup + ": " + err.message);
            }
        } catch (_) {}
        return emptyStore();
    }
}

let Store = loadStore();

function saveStore() {
    try {
        if (!fs.existsSync(STORE_DIR))
            fs.mkdirSync(STORE_DIR, { recursive: true });
        Store.updatedAt = new Date().toISOString();
        Store.maxMatches = MAX_MATCHES;
        const temp = STORE_PATH + ".tmp";
        fs.writeFileSync(temp, JSON.stringify(Store, null, 2));
        try {
            fs.renameSync(temp, STORE_PATH);
        } catch (_) {
            fs.copyFileSync(temp, STORE_PATH);
            try { fs.unlinkSync(temp); } catch (_) {}
        }
    } catch (err) {
        console.log("[CashCup] failed to save points.json: " + err.message);
    }
}

function ensureAccount(accountId) {
    if (!Store.accounts[accountId])
        Store.accounts[accountId] = blankAccount(accountId);
    const account = Store.accounts[accountId];
    if (!Array.isArray(account.placements)) account.placements = [];
    if (!Array.isArray(account.placementHistory)) account.placementHistory = [];
    if (!Array.isArray(account.matchIds)) account.matchIds = [];
    account.maxMatches = MAX_MATCHES;
    return account;
}

function getAccount(accountId) {
    return Store.accounts[accountId] || blankAccount(accountId);
}

function rebuildLeaderboard() {
    const ranked = Object.values(Store.accounts)
        .filter(account => account.gamesPlayed > 0)
        .sort((a, b) => {
            if (b.pointsEarned !== a.pointsEarned) return b.pointsEarned - a.pointsEarned;
            if (b.eliminations !== a.eliminations) return b.eliminations - a.eliminations;
            const aBest = a.bestMatch ? a.bestMatch.placement : 999;
            const bBest = b.bestMatch ? b.bestMatch.placement : 999;
            if (aBest !== bBest) return aBest - bBest;
            return String(a.accountId).localeCompare(String(b.accountId));
        });

    Store.leaderboard = ranked.map((account, index) => ({
        accountId: account.accountId,
        pointsEarned: account.pointsEarned,
        score: account.pointsEarned,
        eliminations: account.eliminations,
        gamesPlayed: account.gamesPlayed,
        maxMatches: MAX_MATCHES,
        bestPlacement: account.bestMatch ? account.bestMatch.placement : null,
        bestMatchPoints: account.bestMatch ? account.bestMatch.pointsEarned : 0,
        rank: index + 1,
        updatedAt: account.lastUpdated
    }));
    return Store.leaderboard;
}

function rankFor(accountId) {
    const leaderboard = rebuildLeaderboard();
    const entry = leaderboard.find(item => item.accountId === accountId);
    return {
        rank: entry ? entry.rank : leaderboard.length + 1,
        totalPlayers: leaderboard.length || 1
    };
}

function percentileFor(rank, totalPlayers) {
    if (!totalPlayers || totalPlayers <= 0)
        return 0;
    return Number(((totalPlayers - rank + 1) / totalPlayers).toFixed(6));
}

function accountView(accountId) {
    const account = getAccount(accountId);
    const standing = rankFor(accountId);
    return Object.assign({}, account, {
        eventId: EVENT_ID,
        eventWindowId: WINDOW_ID,
        matchesPlayed: account.gamesPlayed,
        maxMatches: MAX_MATCHES,
        rank: standing.rank,
        totalPlayers: standing.totalPlayers,
        percentile: percentileFor(standing.rank, standing.totalPlayers)
    });
}

function makeMatchId() {
    return "match-" + Date.now().toString(36) + "-" + Math.random().toString(36).slice(2, 8);
}

function recordMatch(payload) {
    payload = payload && typeof payload === "object" ? payload : {};
    const eventId = payload.eventId || payload.tournamentId || EVENT_ID;
    if (eventId !== EVENT_ID)
        return { ok: false, status: 400, error: "unknown eventId '" + eventId + "'" };

    const accountId = normalizeAccountId(
        payload.accountId ||
        (Array.isArray(payload.teamAccountIds) ? payload.teamAccountIds[0] : "") ||
        payload.playerId || ""
    );
    if (!accountId)
        return { ok: false, status: 400, error: "missing or invalid accountId" };

    let placement = Number(payload.placement ?? payload.finalTeamPlacement ?? payload.place);
    if (!Number.isFinite(placement) || placement < 1)
        return { ok: false, status: 400, error: "invalid placement" };
    placement = Math.floor(placement);

    let eliminations = Number(payload.eliminations ?? payload.numTeamEliminations ?? payload.elims ?? 0);
    if (!Number.isFinite(eliminations) || eliminations < 0)
        eliminations = 0;
    eliminations = Math.min(1000, Math.floor(eliminations));

    let matchId = typeof payload.matchId === "string" ? payload.matchId.trim() : "";
    if (!matchId || matchId.length > 160)
        matchId = makeMatchId();
    matchId = matchId.replace(/[^A-Za-z0-9_.:\-]/g, "_");

    const account = ensureAccount(accountId);

    // Idempotent: a retried POST for the same gameserver match never double counts.
    if (account.matchIds.includes(matchId)) {
        const existing = account.placementHistory.find(item => item.matchId === matchId);
        return {
            ok: true,
            duplicate: true,
            status: 200,
            accountId,
            matchId,
            pointsEarned: existing ? existing.pointsEarned : 0,
            record: existing || null,
            account: accountView(accountId),
            leaderboard: rebuildLeaderboard()
        };
    }

    if (account.gamesPlayed >= MAX_MATCHES) {
        return {
            ok: false,
            status: 409,
            capReached: true,
            error: "Solo Cash Cup match cap reached (" + MAX_MATCHES + "/" + MAX_MATCHES + ")",
            accountId,
            account: accountView(accountId)
        };
    }

    const placementPoints = placementPointsFor(placement);
    const eliminationPoints = eliminationPointsFor(eliminations);
    const pointsEarned = placementPoints + eliminationPoints;
    const reportedPoints = Number(payload.pointsEarned);
    const endTime = new Date().toISOString();

    account.eliminations += eliminations;
    account.gamesPlayed += 1;
    account.pointsEarned += pointsEarned;
    account.score = account.pointsEarned;
    account.placements.push(placement);
    account.matchIds.push(matchId);
    account.lastUpdated = endTime;

    const record = {
        matchId,
        eventId: EVENT_ID,
        accountId,
        placement,
        eliminations,
        placementPoints,
        eliminationPoints,
        pointsEarned,
        reportedPoints: Number.isFinite(reportedPoints) ? reportedPoints : null,
        pointsTotal: account.pointsEarned,
        endTime
    };
    account.placementHistory.push(record);

    if (
        !account.bestMatch ||
        record.pointsEarned > account.bestMatch.pointsEarned ||
        (record.pointsEarned === account.bestMatch.pointsEarned && record.placement < account.bestMatch.placement) ||
        (record.pointsEarned === account.bestMatch.pointsEarned && record.placement === account.bestMatch.placement && record.eliminations > account.bestMatch.eliminations)
    ) {
        account.bestMatch = record;
    }

    rebuildLeaderboard();
    saveStore();

    console.log(
        "[CashCup] MatchEnd account=" + accountId +
        " placement=" + placement +
        " elims=" + eliminations +
        " +" + pointsEarned +
        " -> total=" + account.pointsEarned
    );

    return {
        ok: true,
        duplicate: false,
        status: 200,
        accountId,
        matchId,
        pointsEarned,
        placementPoints,
        eliminationPoints,
        record,
        account: accountView(accountId),
        leaderboard: rebuildLeaderboard()
    };
}

// ---------------------------------------------------------------------------
// Admin operations (used by the loopback-only /admin panel)
// ---------------------------------------------------------------------------

const AdminUndo = [];
const ADMIN_UNDO_LIMIT = 25;

function cloneAccount(account) {
    return account ? JSON.parse(JSON.stringify(account)) : null;
}

function pushUndo(label, before) {
    AdminUndo.push({ label, time: new Date().toISOString(), before: JSON.parse(JSON.stringify(before)) });
    while (AdminUndo.length > ADMIN_UNDO_LIMIT)
        AdminUndo.shift();
}

function recomputeAccount(account) {
    const history = Array.isArray(account.placementHistory) ? account.placementHistory : [];
    account.placementHistory = history;
    account.placements = [];
    account.matchIds = [];
    account.eliminations = 0;
    account.pointsEarned = 0;
    let best = null;

    for (const record of history) {
        const placement = Math.max(1, Math.floor(Number(record.placement) || 100));
        const eliminations = Math.max(0, Math.floor(Number(record.eliminations) || 0));
        const placementPoints = placementPointsFor(placement);
        const eliminationPoints = eliminationPointsFor(eliminations);
        const pointsEarned = placementPoints + eliminationPoints;
        record.placement = placement;
        record.eliminations = eliminations;
        record.placementPoints = placementPoints;
        record.eliminationPoints = eliminationPoints;
        record.pointsEarned = pointsEarned;
        account.pointsEarned += pointsEarned;
        record.pointsTotal = account.pointsEarned;
        account.eliminations += eliminations;
        account.placements.push(placement);
        account.matchIds.push(record.matchId);
        if (
            !best ||
            record.pointsEarned > best.pointsEarned ||
            (record.pointsEarned === best.pointsEarned && record.placement < best.placement) ||
            (record.pointsEarned === best.pointsEarned && record.placement === best.placement && record.eliminations > best.eliminations)
        ) {
            best = record;
        }
    }

    account.gamesPlayed = history.length;
    account.score = account.pointsEarned;
    account.maxMatches = MAX_MATCHES;
    account.bestMatch = best;
    account.lastUpdated = history.length
        ? (history[history.length - 1].endTime || new Date().toISOString())
        : null;
    return account;
}

function finishAdminWrite() {
    for (const account of Object.values(Store.accounts)) {
        if (!account || !Array.isArray(account.placementHistory))
            continue;
        recomputeAccount(account);
    }
    rebuildLeaderboard();
    saveStore();
}

function hasAccount(accountId) {
    return Object.prototype.hasOwnProperty.call(Store.accounts, accountId);
}

function adminState() {
    return {
        storePath: STORE_PATH,
        updatedAt: Store.updatedAt,
        maxMatches: MAX_MATCHES,
        canUndo: AdminUndo.length > 0,
        undoCount: AdminUndo.length,
        undoLabels: AdminUndo.map(entry => ({ label: entry.label, time: entry.time }))
    };
}

function adminRemoveMatch(accountId, matchId) {
    const id = normalizeAccountId(accountId);
    if (!id)
        return { ok: false, status: 400, error: "invalid accountId" };
    if (!matchId || typeof matchId !== "string")
        return { ok: false, status: 400, error: "missing matchId" };
    const account = Store.accounts[id];
    if (!account)
        return { ok: false, status: 404, error: "account has no recorded matches" };
    const history = Array.isArray(account.placementHistory) ? account.placementHistory.slice() : [];
    const index = history.findIndex(item => item && item.matchId === matchId);
    if (index < 0)
        return { ok: false, status: 404, error: "match not found for this account" };

    pushUndo("remove " + matchId + " from " + id, Store.accounts);
    const [removed] = history.splice(index, 1);
    account.placementHistory = history;
    recomputeAccount(account);
    if (account.gamesPlayed === 0)
        delete Store.accounts[id];
    finishAdminWrite();
    console.log("[CashCup][admin] removed match account=" + id + " match=" + matchId + " was=+" + removed.pointsEarned);
    return {
        ok: true,
        removed,
        accountId: id,
        account: hasAccount(id) ? accountView(id) : blankAccount(id),
        leaderboard: rebuildLeaderboard()
    };
}

function adminEditMatch(accountId, matchId, changes) {
    const id = normalizeAccountId(accountId);
    if (!id)
        return { ok: false, status: 400, error: "invalid accountId" };
    const account = Store.accounts[id];
    if (!account)
        return { ok: false, status: 404, error: "account has no recorded matches" };
    const history = Array.isArray(account.placementHistory) ? account.placementHistory : [];
    const record = history.find(item => item && item.matchId === matchId);
    if (!record)
        return { ok: false, status: 404, error: "match not found for this account" };

    const nextPlacement = changes && changes.placement !== undefined && changes.placement !== ""
        ? Number(changes.placement)
        : Number(record.placement);
    if (!Number.isFinite(nextPlacement) || nextPlacement < 1)
        return { ok: false, status: 400, error: "placement must be 1 or higher" };
    let nextElims = record.eliminations;
    if (changes && changes.eliminations !== undefined && changes.eliminations !== "")
        nextElims = Number(changes.eliminations);
    if (!Number.isFinite(nextElims) || nextElims < 0)
        return { ok: false, status: 400, error: "eliminations must be 0 or higher" };

    pushUndo("edit " + matchId + " on " + id, Store.accounts);
    record.placement = Math.floor(nextPlacement);
    record.eliminations = Math.min(1000, Math.floor(nextElims));
    finishAdminWrite();
    console.log("[CashCup][admin] edited match account=" + id + " match=" + matchId +
                " placement=" + record.placement + " elims=" + record.eliminations);
    return {
        ok: true,
        record,
        accountId: id,
        account: accountView(id),
        leaderboard: rebuildLeaderboard()
    };
}

function adminResetAccount(accountId) {
    const id = normalizeAccountId(accountId);
    if (!id)
        return { ok: false, status: 400, error: "invalid accountId" };
    if (!hasAccount(id))
        return { ok: false, status: 404, error: "account not found" };
    pushUndo("reset account " + id, Store.accounts);
    delete Store.accounts[id];
    finishAdminWrite();
    console.log("[CashCup][admin] reset account=" + id);
    return { ok: true, accountId: id, leaderboard: rebuildLeaderboard() };
}

function adminResetAll() {
    pushUndo("reset all accounts", Store.accounts);
    Store.accounts = {};
    Store.leaderboard = [];
    finishAdminWrite();
    console.log("[CashCup][admin] reset all accounts");
    return { ok: true, leaderboard: Store.leaderboard };
}

function adminUndo() {
    const entry = AdminUndo.pop();
    if (!entry)
        return { ok: false, status: 409, error: "nothing to undo" };
    Store.accounts = JSON.parse(JSON.stringify(entry.before || {}));
    finishAdminWrite();
    console.log("[CashCup][admin] undo: " + entry.label);
    return { ok: true, label: entry.label, leaderboard: Store.leaderboard };
}

function adminReload() {
    Store = loadStore();
    rebuildLeaderboard();
    console.log("[CashCup][admin] reloaded points.json from disk");
    return { ok: true };
}

// ---------------------------------------------------------------------------
// Native tournament response builders
// ---------------------------------------------------------------------------
function scoreEntryFor(accountOrId, eventId, windowId, rankOverride) {
    const account = typeof accountOrId === "string" ? getAccount(accountOrId) : accountOrId;
    const accountId = account.accountId;
    const standing = rankFor(accountId);
    const rank = rankOverride || standing.rank;
    const totalPlayers = Math.max(standing.totalPlayers, Store.leaderboard.length || 0, 1);
    const pointBreakdown = {};

    for (const match of account.placementHistory || []) {
        const placementKey = "PLACEMENT_STAT_INDEX:" + match.placement;
        if (!pointBreakdown[placementKey])
            pointBreakdown[placementKey] = { timesAchieved: 0, pointsEarned: 0 };
        pointBreakdown[placementKey].timesAchieved += 1;
        pointBreakdown[placementKey].pointsEarned += match.placementPoints;

        if (match.eliminations > 0 || match.eliminationPoints > 0) {
            const elimsKey = "TEAM_ELIMS_STAT_INDEX:" + match.eliminations;
            if (!pointBreakdown[elimsKey])
                pointBreakdown[elimsKey] = { timesAchieved: 0, pointsEarned: 0 };
            pointBreakdown[elimsKey].timesAchieved += 1;
            pointBreakdown[elimsKey].pointsEarned += match.eliminationPoints;
        }
    }

    const sessionHistory = (account.placementHistory || []).slice().reverse().map(match => ({
        sessionId: match.matchId,
        endTime: match.endTime,
        pointsEarned: match.pointsEarned,
        placement: match.placement,
        eliminations: match.eliminations,
        trackedStats: {
            PLACEMENT_STAT_INDEX: match.placement,
            TEAM_ELIMS_STAT_INDEX: match.eliminations,
            VICTORY_ROYALE_STAT: match.placement === 1 ? 1 : 0,
            MATCH_PLAYED_STAT: 1,
            PLACEMENT_TIEBREAKER_STAT: match.placement,
            TIME_ALIVE_STAT: 0,
            ELIMINATION_POINTS_STAT: match.eliminationPoints,
            PLACEMENT_POINTS_STAT: match.placementPoints,
            POINTS_EARNED_STAT: match.pointsEarned
        }
    }));

    return {
        gameId: "Fortnite",
        eventId: eventId || EVENT_ID,
        eventWindowId: windowId || WINDOW_ID,
        teamId: accountId,
        teamAccountIds: [accountId],
        liveSessionId: null,
        pointsEarned: account.pointsEarned,
        score: account.pointsEarned,
        rank,
        percentile: percentileFor(rank, totalPlayers),
        tokens: ["GroupIdentity_GeoIdentity_fortnite"],
        pointBreakdown,
        sessionHistory,
        unscoredSessions: [],
        matchesPlayed: account.gamesPlayed,
        maxMatches: MAX_MATCHES,
        eliminations: account.eliminations,
        placements: account.placements.slice(),
        bestMatch: account.bestMatch
    };
}

function historyEntryFor(accountOrId, eventId, windowId, rankOverride) {
    const flat = scoreEntryFor(accountOrId, eventId, windowId, rankOverride);
    const { gameId, eventId: EventId, eventWindowId, ...rest } = flat;
    return {
        scoreKey: {
            gameId,
            eventId: EventId,
            eventWindowId,
            _scoreId: null
        },
        ...rest
    };
}

function currentTimes() {
    const now = Date.now();
    const minute = 60 * 1000;
    return {
        announcementTime: new Date(now - 24 * 60 * minute).toISOString(),
        countdownBeginTime: new Date(now - 45 * minute).toISOString(),
        beginTime: new Date(now - 30 * minute).toISOString(),
        endTime: new Date(now + 6 * 60 * minute).toISOString()
    };
}

function buildScoringRules() {
    const table = activePlacementTable();
    const cfg = getTournamentConfig();
    const placementTiers = [];
    for (let place = table.length; place >= 1; place--) {
        const below = place < table.length ? table[place] : 0;
        const delta = table[place - 1] - below;
        if (delta > 0) {
            placementTiers.push({
                keyValue: place,
                pointsEarned: delta,
                multiplicative: false
            });
        }
    }
    const rules = [
        { trackedStat: "PLACEMENT_STAT_INDEX", matchRule: "lte", rewardTiers: placementTiers }
    ];
    if (cfg.eliminationPoints > 0) {
        rules.push({
            trackedStat: "TEAM_ELIMS_STAT_INDEX",
            matchRule: "gte",
            rewardTiers: [{ keyValue: 1, pointsEarned: cfg.eliminationPoints, multiplicative: true }]
        });
    }
    return rules;
}

function buildScoringRuleSet() {
    return { [SCORING_ID]: buildScoringRules() };
}

function loadTournamentTemplate() {
    const templatePath = path.join(__dirname, "..", "..", "responses", "Athena", "Tournament", "tournament.json");
    try {
        return JSON.parse(fs.readFileSync(templatePath, "utf8"));
    } catch (err) {
        console.log("[CashCup] failed to load tournament.json template: " + err.message);
        return null;
    }
}

function buildDownload(accountId) {
    const id = normalizeAccountId(accountId) || "";
    const account = getAccount(id);
    const tournament = loadTournamentTemplate();
    const times = currentTimes();
    const scoreEntry = scoreEntryFor(account, EVENT_ID, WINDOW_ID);

    if (!tournament)
        return { player: { accountId: id, tokens: [], teams: {}, persistentScores: {} }, events: [], templates: [], scores: [scoreEntry] };

    tournament.player = Object.assign({}, tournament.player, {
        tokens: Array.from(new Set([...(tournament.player.tokens || []), "CashCup_S24_Solo"])),
        gameId: "Fortnite",
        accountId: id,
        // Native FPlayerTournamentInfo::Teams maps eventId -> teamId (the account id for solo).
        teams: id ? { [EVENT_ID]: id } : {},
        pendingPayouts: [],
        pendingPenalties: {},
        persistentScores: Object.assign({}, tournament.player.persistentScores || {}, id ? {
            SoloCashCup: account.pointsEarned,
            [EVENT_ID]: account.pointsEarned
        } : {}),
        groupIdentity: {}
    });

    tournament.scoringRuleSets = buildScoringRuleSet();
    tournament.scores = [scoreEntry];

    if (Array.isArray(tournament.events) && tournament.events[0]) {
        const event = tournament.events[0];
        event.eventId = EVENT_ID;
        event.announcementTime = times.announcementTime;
        event.beginTime = times.beginTime;
        event.endTime = times.endTime;
        event.displayDataId = DISPLAY_DATA_ID;
        event.link = Object.assign({}, event.link || {}, {
            type: "br:tournament",
            code: "tournament_" + EVENT_ID,
            version: 1
        });

        if (Array.isArray(event.eventWindows) && event.eventWindows[0]) {
            const windows = [event.eventWindows[0]];
            const window = windows[0];
            window.eventWindowId = WINDOW_ID;
            window.eventTemplateId = TEMPLATE_ID;
            window.countdownBeginTime = times.countdownBeginTime;
            window.beginTime = times.beginTime;
            window.endTime = times.endTime;
            window.leaderboardId = LEADERBOARD_ID;
            window.scoreLocations = [{
                leaderboardId: LEADERBOARD_ID,
                leaderboardDefId: LEADERBOARD_ID,
                scoreId: null,
                scoreMode: "window",
                isMainWindowLeaderboard: true,
                windowEndCondition: null
            }];
            window.metadata = Object.assign({}, window.metadata || {}, { RoundType: "Qualifiers" });
            event.eventWindows = windows;
        }
    }

    if (Array.isArray(tournament.templates) && tournament.templates[0]) {
        const template = tournament.templates[0];
        template.eventTemplateId = TEMPLATE_ID;
        template.playlistId = CASH_CUP_PLAYLIST;
        template.matchCap = MAX_MATCHES;
        template.scoringRuleSetId = SCORING_ID;
        template.scoringRules = buildScoringRules();
        template.tiebreakerFormula = Object.assign({}, template.tiebreakerFormula || {}, {
            components: [
                { trackedStat: "VICTORY_ROYALE_STAT", bits: 4, aggregation: "sum", multiplier: null },
                { trackedStat: "TEAM_ELIMS_STAT_INDEX", bits: 13, aggregation: "avg", multiplier: 100 },
                { trackedStat: "PLACEMENT_TIEBREAKER_STAT", bits: 14, aggregation: "avg", multiplier: 100 },
                { trackedStat: "TIME_ALIVE_STAT", bits: 11, aggregation: "avg", multiplier: null }
            ]
        });
        if (Array.isArray(template.rankingTiers)) {
            // Keep the template schema; the ranking reward tiers are cosmetic in this local event.
        }
    }

    if (Array.isArray(tournament.leaderboardDefs) && tournament.leaderboardDefs[0]) {
        const def = tournament.leaderboardDefs[0];
        def.leaderboardDefId = LEADERBOARD_ID;
        def.scoringRuleSetId = SCORING_ID;
        def.maxSessionHistorySize = MAX_MATCHES;
    }

    tournament.resolvedWindowLocations = {
        ["Fortnite:" + EVENT_ID + ":" + WINDOW_ID]: ["Fortnite:" + EVENT_ID + ":" + WINDOW_ID]
    };

    console.log("[CashCup] Synced download/events for account=" + id);
    return tournament;
}

function buildHistory(accountId, eventId, windowId) {
    const id = normalizeAccountId(accountId) || "";
    const account = getAccount(id);
    const entry = historyEntryFor(account, eventId || EVENT_ID, windowId || WINDOW_ID);
    return [entry];
}

function buildLeaderboard(eventId, windowId, accountId) {
    const id = normalizeAccountId(accountId) || "";
    const leaderboard = rebuildLeaderboard();
    const entries = leaderboard.map(item => {
        const account = getAccount(item.accountId);
        return scoreEntryFor(account, eventId || EVENT_ID, windowId || WINDOW_ID, item.rank);
    });

    if (id && !leaderboard.some(item => item.accountId === id)) {
        const account = getAccount(id);
        entries.push(scoreEntryFor(account, eventId || EVENT_ID, windowId || WINDOW_ID, entries.length + 1));
    }

    const templateEntry = entries[0] || scoreEntryFor(blankAccount(id || "account"), eventId || EVENT_ID, windowId || WINDOW_ID);
    const template = loadTournamentTemplate();
    const baseEntry = template && template.templates ? {
        gameId: "Fortnite",
        eventId: eventId || EVENT_ID,
        eventWindowId: windowId || WINDOW_ID,
        teamAccountIds: id ? [id] : [],
        pointsEarned: 0,
        score: 0.0,
        rank: 1,
        percentile: 1.0,
        tokens: ["GroupIdentity_GeoIdentity_fortnite"],
        teamId: id || "",
        liveSessionId: null,
        pointBreakdown: {},
        sessionHistory: []
    } : templateEntry;

    return {
        gameId: "Fortnite",
        eventId: eventId || EVENT_ID,
        eventWindowId: windowId || WINDOW_ID,
        page: 0,
        totalPages: 1,
        updatedTime: new Date().toISOString(),
        entryTemplate: baseEntry,
        entries,
        liveSessions: {}
    };
}

function buildTournamentAndHistory(accountId) {
    const templatePath = path.join(__dirname, "..", "..", "responses", "Athena", "Tournament", "tournamentandhistory.json");
    let response;
    try {
        response = JSON.parse(fs.readFileSync(templatePath, "utf8"));
    } catch (_) {
        response = { eventTournaments: [], eventWindowHistories: [] };
    }
    const account = getAccount(normalizeAccountId(accountId) || "");
    const times = currentTimes();
    const eventTournament = Array.isArray(response.eventTournaments) && response.eventTournaments[0] ? response.eventTournaments[0] : {};
    eventTournament.tournamentId = EVENT_ID;
    eventTournament.displayDataId = DISPLAY_DATA_ID;
    eventTournament.announcementTime = times.announcementTime;
    eventTournament.beginTime = times.beginTime;
    eventTournament.endTime = times.endTime;
    if (Array.isArray(eventTournament.eventWindows) && eventTournament.eventWindows[0]) {
        const window = eventTournament.eventWindows[0];
        window.eventWindowId = WINDOW_ID;
        window.countdownBeginTime = times.countdownBeginTime;
        window.beginTime = times.beginTime;
        window.endTime = times.endTime;
        window.eventData = {
            playlistId: CASH_CUP_PLAYLIST,
            matchCap: MAX_MATCHES,
            scoringRules: buildScoringRules(),
            rewardTable: []
        };
    }
    response.eventTournaments = [eventTournament];
    response.player = Object.assign({}, response.player || {}, {
        accountId: normalizeAccountId(accountId) || "",
        pointsEarned: account.pointsEarned,
        matchesPlayed: account.gamesPlayed,
        maxMatches: MAX_MATCHES,
        eliminations: account.eliminations
    });
    response.eventWindowHistories = (account.placementHistory || []).map(match => ({
        tournamentId: EVENT_ID,
        eventWindowId: WINDOW_ID,
        matchIds: [match.matchId],
        teammateIds: [],
        payload: {
            pointsEarned: match.pointsEarned,
            pointBreakdown: {
                ["PLACEMENT_STAT_INDEX:" + match.placement]: { timesAchieved: 1, pointsEarned: match.placementPoints },
                ["TEAM_ELIMS_STAT_INDEX:" + match.eliminations]: { timesAchieved: 1, pointsEarned: match.eliminationPoints }
            }
        }
    }));
    return response;
}

// ---------------------------------------------------------------------------
// Routes
// ---------------------------------------------------------------------------
express.get("/cashcup/api/queue-state", async (req, res) => {
    res.json(getQueueState());
});

express.get("/cashcup/api/points/:accountId", async (req, res) => {
    const id = normalizeAccountId(req.params.accountId);
    if (!id) {
        res.status(400).json({ error: "invalid accountId" });
        return;
    }
    res.json(accountView(id));
});

express.get("/cashcup/api/leaderboard", async (req, res) => {
    rebuildLeaderboard();
    res.json({
        eventId: EVENT_ID,
        eventWindowId: WINDOW_ID,
        maxMatches: MAX_MATCHES,
        updatedAt: Store.updatedAt,
        entries: Store.leaderboard
    });
});

async function handleReport(req, res) {
    const result = recordMatch(req.body || {});
    if (!result.ok) {
        const body = Object.assign({ accepted: false }, result);
        delete body.status;
        res.status(result.status || 400).json(body);
        return;
    }
    res.status(200).json(Object.assign({ accepted: true }, result));
}

express.post("/fortnite/api/game/v2/events/reporttournamentstats", handleReport);
express.post("/cashcup/api/report", handleReport);

express.cashcup = {
    EVENT_ID,
    WINDOW_ID,
    TEMPLATE_ID,
    SCORING_ID,
    LEADERBOARD_ID,
    CASH_CUP_PLAYLIST,
    LEGACY_SHOWDOWN_PLAYLIST,
    MAX_MATCHES,
    TOURNAMENT_MODES,
    FNCS_PLACEMENT_POINTS,
    CASH_CUP_PLACEMENT_POINTS,
    get ELIMINATION_POINTS() { return getTournamentConfig().eliminationPoints; },
    PLACEMENT_POINTS,
    MAX_PLACEMENT,
    normalizeTournamentMode,
    getTournamentConfig,
    setTournamentMode,
    placementPointsFor,
    eliminationPointsFor,
    pointsForResult,
    normalizeAccountId,
    normalizePlaylist,
    isCashCupPlaylist,
    recordQueue,
    setQueueMode,
    getQueueState,
    QUEUE_PATH,
    recordMatch,
    getAccount,
    accountView,
    rebuildLeaderboard,
    scoreEntryFor,
    historyEntryFor,
    buildScoringRules,
    buildDownload,
    buildHistory,
    buildLeaderboard,
    buildTournamentAndHistory,
    getStore: () => Store,
    reloadStore: () => { Store = loadStore(); return Store; },
    adminState,
    adminRemoveMatch,
    adminEditMatch,
    adminResetAccount,
    adminResetAll,
    adminUndo,
    adminReload
};

module.exports = express;
