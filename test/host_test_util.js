// Shared helpers for the node + g++ host tests.
const fs = require('fs');
const path = require('path');

// recursive delete that also works on old node (fs.rmSync needs >= 14.14; WSL Ubuntu 20.04 ships 10.x)
function removeTree(target) {
    if (fs.rmSync) return fs.rmSync(target, { recursive: true, force: true });
    if (!fs.existsSync(target)) return;
    for (const entry of fs.readdirSync(target)) {
        const full = path.join(target, entry);
        if (fs.lstatSync(full).isDirectory()) removeTree(full); else fs.unlinkSync(full);
    }
    fs.rmdirSync(target);
}

module.exports = { removeTree };
