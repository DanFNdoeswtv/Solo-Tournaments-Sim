// Lawin X Jinx: LawinServer by Lawin0129 (GPL-3.0), shipped with Jinxed Reboot
process.title = "Lawin X Jinx";
const Express = require("express");
const express = Express();
const fs = require("fs");
const path = require("path");
const cookieParser = require("cookie-parser");

express.use(Express.json());
express.use(Express.urlencoded({ extended: true }));
express.use(Express.static('public'));
express.use(cookieParser());

fs.readdirSync(path.join(__dirname, "src", "routes")).forEach((fileName) => {
    if (fileName.endsWith(".js")) {
        express.use(require(`./src/routes/${fileName}`));
    }
});

const port = process.env.PORT || 3551;
express.listen(port, () => {
    console.log("\x1b[35m _                    _        __  __      _ _          \x1b[0m");
    console.log("\x1b[35m| |    __ ___      __(_)_ __   \\ \\/ /     | (_)_ __ __  __\x1b[0m");
    console.log("\x1b[35m| |   / _` \\ \\ /\\ / /| | '_ \\   \\  /   _  | | | '_ \\\\ \\/ /\x1b[0m");
    console.log("\x1b[36m| |__| (_| |\\ V  V / | | | | |  /  \\  | |_| | | | | |>  < \x1b[0m");
    console.log("\x1b[36m|_____\\__,_| \\_/\\_/  |_|_| |_| /_/\\_\\  \\___/|_|_| |_/_/\\_\\\x1b[0m");
    console.log("");
    console.log("\x1b[35mLawin X Jinx\x1b[0m is listening on port " + port + " (LawinServer by Lawin0129, shipped with Jinxed Reboot)");
    console.log("Close this window to stop the backend.");

    require("./src/xmpp/xmpp");
}).on("error", (err) => {
    if (err.code == "EADDRINUSE") console.log(`\x1b[31mERROR\x1b[0m: Port ${port} is already in use!`);
    else throw err;

    process.exit(0);
});

try {
    if (!fs.existsSync(path.join(process.env.LOCALAPPDATA, "Lawin X Jinx"))) fs.mkdirSync(path.join(process.env.LOCALAPPDATA, "Lawin X Jinx"));
} catch (err) {
    // fallback
    if (!fs.existsSync(path.join(__dirname, "ClientSettings"))) fs.mkdirSync(path.join(__dirname, "ClientSettings"));
}

// if endpoint not found, return this error
express.use((req, res, next) => {
    var XEpicErrorName = "errors.com.lawinserver.common.not_found";
    var XEpicErrorCode = 1004;

    res.set({
        'X-Epic-Error-Name': XEpicErrorName,
        'X-Epic-Error-Code': XEpicErrorCode
    });

    res.status(404);
    res.json({
        "errorCode": XEpicErrorName,
        "errorMessage": "Sorry the resource you were trying to find could not be found",
        "numericErrorCode": XEpicErrorCode,
        "originatingService": "any",
        "intent": "prod"
    });
});
