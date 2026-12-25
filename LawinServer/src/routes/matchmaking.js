const Express = require("express");
const express = Express.Router();
const fs = require("fs");
const path = require("path");
const iniparser = require("ini");
const config = iniparser.parse(fs.readFileSync(path.join(__dirname, "..", "..", "Config", "config.ini")).toString());
const functions = require("./../utils/functions");
const cashcup = require("./cashcup.js").cashcup;

let lastBuildUniqueId = "0";
let pendingJoinUntil = 0;

function playlistFromTicket(req) {
    for (const key of ["playlistName", "playlistname", "playlist", "playlistId", "playlistid"]) {
        if (req.query[key]) return String(Array.isArray(req.query[key]) ? req.query[key][0] : req.query[key]);
    }
    const bucket = String(req.query.bucketId || "");
    const match = bucket.match(/Playlist_[A-Za-z0-9_]+/i);
    return match ? match[0] : "";
}

express.get("/fortnite/api/matchmaking/session/findPlayer/*", async (req, res) => {
    res.status(200);
    res.end();
})

express.get("/fortnite/api/game/v2/matchmakingservice/ticket/player/*", async (req, res) => {
    if (req.query.bucketId) {
        lastBuildUniqueId = String(req.query.bucketId).split(":")[0] || lastBuildUniqueId;
        res.cookie("currentbuildUniqueId", lastBuildUniqueId);
    }
    const accountId = decodeURIComponent(String(req.params[0] || "").split("@")[0].split("/").pop() || "");
    const state = cashcup.recordQueue(accountId, playlistFromTicket(req));
    console.log("[Matchmaking] ticket account=" + accountId + " playlist=" + state.playlist + " buildUniqueId=" + lastBuildUniqueId);
    if (state.isCashCup) {
        console.log("[CashCup] Matchmaking playlist=" + state.playlist);
    }

    res.json({
        "serviceUrl": "ws://127.0.0.1",
        "ticketType": "mms-player",
        "payload": "69=",
        "signature": "420="
    });
})

express.get("/fortnite/api/game/v2/matchmaking/account/:accountId/session/:sessionId", async (req, res) => {
    res.json({
        "accountId": req.params.accountId,
        "sessionId": req.params.sessionId,
        "key": "AOJEv8uTFmUh7XM2328kq9rlAzeQ5xzWzPIiyKn2s7s="
    })
})

express.get("/fortnite/api/matchmaking/session/:session_id", async (req, res) => {
    const state = cashcup.getQueueState();
    const isCashCup = state.isCashCup === true;
    const playlist = state.playlist && /^Playlist_[A-Za-z0-9_]+$/.test(state.playlist)
        ? state.playlist
        : (isCashCup ? cashcup.CASH_CUP_PLAYLIST : "Playlist_DefaultSolo");

    res.json({
        "id": req.params.session_id,
        "ownerId": functions.MakeID().replace(/-/ig, "").toUpperCase(),
        "ownerName": "[DS]fortnite-liveeugcec1c2e30ubrcore0a-z8hj-1968",
        "serverName": "[DS]fortnite-liveeugcec1c2e30ubrcore0a-z8hj-1968",
        "serverAddress": config.GameServer.ip,
        "serverPort": Number(config.GameServer.port),
        "maxPublicPlayers": isCashCup ? 100 : 220,
        "openPublicPlayers": isCashCup ? 99 : 175,
        "maxPrivatePlayers": 0,
        "openPrivatePlayers": 0,
        "attributes": {
          "REGION_s": "EU",
          "GAMEMODE_s": "FORTATHENA",
          "ALLOWBROADCASTING_b": true,
          "SUBREGION_s": "GB",
          "DCID_s": "FORTNITE-LIVEEUGCEC1C2E30UBRCORE0A-14840880",
          "tenant_s": "Fortnite",
          "MATCHMAKINGPOOL_s": "Any",
          "STORMSHIELDDEFENSETYPE_i": 0,
          "HOTFIXVERSION_i": 0,
          "PLAYLISTNAME_s": playlist,
          "SESSIONKEY_s": functions.MakeID().replace(/-/ig, "").toUpperCase(),
          "TENANT_s": "Fortnite",
          "BEACONPORT_i": 15009
        },
        "publicPlayers": [],
        "privatePlayers": [],
        "totalPlayers": isCashCup ? 1 : 45,
        "allowJoinInProgress": false,
        "shouldAdvertise": false,
        "isDedicated": false,
        "usesStats": false,
        "allowInvites": false,
        "usesPresence": false,
        "allowJoinViaPresence": true,
        "allowJoinViaPresenceFriendsOnly": false,
        "buildUniqueId": req.cookies.currentbuildUniqueId || lastBuildUniqueId || "0", // buildUniqueId is different for every build, this uses the netver of the version you're currently using
        "lastUpdated": new Date().toISOString(),
        "started": false
      });
    pendingJoinUntil = Date.now() + 15000;
    console.log("[Matchmaking] session=" + req.params.session_id + " playlist=" + playlist + " buildUniqueId=" + (req.cookies.currentbuildUniqueId || lastBuildUniqueId || "0"));
})

express.get("/matchmaking/api/pending-join", (req, res) => {
    const pending = Date.now() <= pendingJoinUntil;
    if (pending) pendingJoinUntil = 0;
    res.json({ ok: true, pending });
})

express.post("/fortnite/api/matchmaking/session/*/join", async (req, res) => {
    res.status(204);
    res.end();
})

express.post("/fortnite/api/matchmaking/session/matchMakingRequest", async (req, res) => {
    res.json([])
})

module.exports = express;
