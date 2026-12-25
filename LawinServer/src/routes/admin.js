// Loopback-only admin panel for Lawin X Jinx (Solo Cash Cup points + queue).
// Loaded by index.js like every other route. The panel itself lives in
// public/admin.html and talks to the /admin/api/* JSON endpoints below.
const Express = require("express");
const express = Express.Router();
const fs = require("fs");
const path = require("path");
const cashcup = require("./cashcup.js").cashcup;

const ADMIN_PAGE = path.join(__dirname, "..", "..", "public", "admin.html");
const POINTS_PATH = path.join(__dirname, "..", "..", "CashCup", "points.json");
const SRC_DIR = path.join(__dirname, "..");
const BACKUP_DIR = path.join(__dirname, "..", "..", "backups");
const RecentActions = [];
const MAX_RECENT_ACTIONS = 40;

function isLoopback(req) {
    const ip = (req.socket && req.socket.remoteAddress) || "";
    return ip === "127.0.0.1" || ip === "::1" || ip === "::ffff:127.0.0.1";
}

function adminGuard(req, res, next) {
    if (isLoopback(req))
        return next();
    return res.status(403).json({ ok: false, error: "admin panel is loopback-only" });
}

function note(req, text) {
    RecentActions.unshift({ time: new Date().toISOString(), action: text, from: (req.socket && req.socket.remoteAddress) || "" });
    if (RecentActions.length > MAX_RECENT_ACTIONS)
        RecentActions.length = MAX_RECENT_ACTIONS;
}

function stamp() {
    const d = new Date();
    const pad = n => String(n).padStart(2, "0");
    return d.getFullYear() + pad(d.getMonth() + 1) + pad(d.getDate()) + "-" +
        pad(d.getHours()) + pad(d.getMinutes()) + pad(d.getSeconds());
}

function buildOverview() {
    cashcup.rebuildLeaderboard();
    const store = cashcup.getStore();
    const accounts = Object.keys(store.accounts || {})
        .map(id => cashcup.accountView(id))
        .sort((a, b) => {
            if (b.pointsEarned !== a.pointsEarned) return b.pointsEarned - a.pointsEarned;
            if (b.eliminations !== a.eliminations) return b.eliminations - a.eliminations;
            return String(a.accountId).localeCompare(String(b.accountId));
        });
    const adminInfo = cashcup.adminState();
    const tournamentConfig = cashcup.getTournamentConfig();
    return {
        ok: true,
        server: {
            name: "Lawin X Jinx",
            pid: process.pid,
            node: process.version,
            port: Number(process.env.PORT) || 3551,
            uptimeSeconds: Math.floor(process.uptime()),
            time: new Date().toISOString()
        },
        queue: cashcup.getQueueState(),
        cashCup: {
            eventId: cashcup.EVENT_ID,
            eventWindowId: cashcup.WINDOW_ID,
            maxMatches: cashcup.MAX_MATCHES,
            eliminationPoints: tournamentConfig.eliminationPoints,
            tournamentMode: tournamentConfig.id,
            tournamentConfig,
            availableModes: cashcup.TOURNAMENT_MODES,
            updatedAt: store.updatedAt || null,
            accounts: Object.keys(store.accounts || {}).length,
            gamesPlayed: Object.values(store.accounts || {}).reduce((sum, a) => sum + (a.gamesPlayed || 0), 0),
            pointsEarned: Object.values(store.accounts || {}).reduce((sum, a) => sum + (a.pointsEarned || 0), 0),
            storePath: POINTS_PATH,
            canUndo: adminInfo.canUndo,
            undoCount: adminInfo.undoCount,
            undoLabels: adminInfo.undoLabels
        },
        accounts,
        leaderboard: store.leaderboard || [],
        recentActions: RecentActions
    };
}

function sendResult(res, result) {
    if (result && result.ok === false && result.status)
        return res.status(result.status).json(result);
    return res.json(result);
}

express.use("/admin", adminGuard);

function sendAdminPage(res) {
    res.set("Cache-Control", "no-store");
    fs.readFile(ADMIN_PAGE, "utf8", (err, html) => {
        if (err) {
            res.status(500).type("text/plain").send("admin panel page missing: " + err.message);
            return;
        }
        res.type("html").send(html);
    });
}

express.get("/", (req, res) => {
    sendAdminPage(res);
});

express.get("/admin", (req, res) => {
    sendAdminPage(res);
});

express.get("/admin/api/overview", (req, res) => {
    res.set("Cache-Control", "no-store");
    try {
        res.json(buildOverview());
    } catch (err) {
        res.status(500).json({ ok: false, error: "overview failed: " + err.message });
    }
});

express.get("/admin/api/export", (req, res) => {
    res.set("Cache-Control", "no-store");
    try {
        res.set("Content-Disposition", 'attachment; filename="cashcup-points.json"');
        res.type("application/json").send(fs.readFileSync(POINTS_PATH, "utf8"));
    } catch (err) {
        res.status(404).json({ ok: false, error: "points.json not found: " + err.message });
    }
});

express.post("/admin/api/set-mode", (req, res) => {
    try {
        const raw = String((req.body && req.body.mode) || "").trim().toLowerCase();
        if (raw !== "tournament" && raw !== "cashcup" && raw !== "arena") {
            return res.status(400).json({ ok: false, error: "mode must be 'tournament' or 'arena'" });
        }
        const queue = cashcup.setQueueMode(raw, req.body && req.body.accountId);
        note(req, "queue mode -> " + (queue.isCashCup ? queue.tournamentLabel : "normal"));
        res.json({ ok: true, queue });
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

express.post("/admin/api/set-tournament-mode", (req, res) => {
    try {
        const raw = String((req.body && req.body.mode) || "").trim().toLowerCase();
        if (raw !== "solo_fncs" && raw !== "solo_cash_cup" && raw !== "fncs" && raw !== "cashcup") {
            return res.status(400).json({ ok: false, error: "mode must be 'solo_fncs' or 'solo_cash_cup'" });
        }
        const queue = cashcup.setTournamentMode(raw);
        const tournamentConfig = cashcup.getTournamentConfig();
        note(req, "tournament mode -> " + tournamentConfig.label);
        res.json({ ok: true, queue, tournamentConfig });
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

express.post("/admin/api/remove-match", (req, res) => {
    try {
        const result = cashcup.adminRemoveMatch(req.body && req.body.accountId, req.body && req.body.matchId);
        if (result.ok) note(req, "remove match " + req.body.matchId + " from " + req.body.accountId);
        sendResult(res, result);
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

express.post("/admin/api/edit-match", (req, res) => {
    try {
        const body = req.body || {};
        const result = cashcup.adminEditMatch(body.accountId, body.matchId, {
            placement: body.placement,
            eliminations: body.eliminations
        });
        if (result.ok) {
            note(req, "edit match " + body.matchId + " on " + body.accountId +
                " -> #" + result.record.placement + " / " + result.record.eliminations + " elims");
        }
        sendResult(res, result);
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

express.post("/admin/api/reset-account", (req, res) => {
    try {
        const result = cashcup.adminResetAccount(req.body && req.body.accountId);
        if (result.ok) note(req, "reset account " + req.body.accountId);
        sendResult(res, result);
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

express.post("/admin/api/reset-all", (req, res) => {
    try {
        if (!req.body || req.body.confirm !== true)
            return res.status(400).json({ ok: false, error: "confirm:true is required to reset all accounts" });
        const result = cashcup.adminResetAll();
        note(req, "reset all accounts");
        sendResult(res, result);
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

express.post("/admin/api/undo", (req, res) => {
    try {
        const result = cashcup.adminUndo();
        if (result.ok) note(req, "undo: " + result.label);
        sendResult(res, result);
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

express.post("/admin/api/reload", (req, res) => {
    try {
        cashcup.adminReload();
        note(req, "reloaded points.json from disk");
        res.json({ ok: true });
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

// Manual backups: "points" copies points.json, "src" snapshots backend src/.
express.post("/admin/api/backup", (req, res) => {
    try {
        const target = (req.body && req.body.target) || "points";
        fs.mkdirSync(BACKUP_DIR, { recursive: true });
        if (target === "points") {
            if (!fs.existsSync(POINTS_PATH))
                return res.status(404).json({ ok: false, error: "points.json not found" });
            const file = path.join(BACKUP_DIR, "cashcup-points-" + stamp() + ".json");
            fs.copyFileSync(POINTS_PATH, file);
            note(req, "backup points -> " + path.basename(file));
            return res.json({ ok: true, target: "points", path: file, bytes: fs.statSync(file).size });
        }
        if (target === "src") {
            const dir = path.join(BACKUP_DIR, "src-" + stamp());
            fs.cpSync(SRC_DIR, dir, { recursive: true, force: true, errorOnExist: false });
            note(req, "backup src -> " + path.basename(dir));
            return res.json({ ok: true, target: "src", path: dir });
        }
        return res.status(400).json({ ok: false, error: "target must be 'points' or 'src'" });
    } catch (err) {
        res.status(500).json({ ok: false, error: "backup failed: " + err.message });
    }
});

// Convenience: add a match from the panel's "Log match" form. Reuses the real
// scoring/cap/idempotency rules so admin entries look exactly like game reports.
express.post("/admin/api/add-match", (req, res) => {
    try {
        const body = req.body || {};
        const result = cashcup.recordMatch({
            accountId: body.accountId,
            placement: body.placement,
            eliminations: body.eliminations,
            matchId: body.matchId
        });
        if (result.ok) {
            note(req, "log match " + result.matchId + " for " + result.accountId +
                " (#" + result.record.placement + ", " + result.record.eliminations + " elims, +" +
                result.pointsEarned + ")");
        }
        sendResult(res, result);
    } catch (err) {
        res.status(500).json({ ok: false, error: err.message });
    }
});

module.exports = express;
