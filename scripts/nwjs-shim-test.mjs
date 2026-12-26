import assert from 'node:assert/strict';
import nodeFs from 'node:fs';
import os from 'node:os';
import nodePath from 'node:path';
import vm from 'node:vm';

const shimPath = nodePath.resolve(import.meta.dirname, '..', 'Packages', 'VNDegenKit', 'Sources', 'WebRuntime', 'Resources', 'nwjs-shim.js');
const shimTemplate = nodeFs.readFileSync(shimPath, 'utf8');

function loadShim(root, opts = {}) {
    const config = {
        runtime: 'nwjs',
        cwd: root,
        appPath: root,
        platform: 'darwin',
        storage: false,
        startURL: 'file://' + root + '/index.html',
        version: '0.0.0',
    };
    const source = shimTemplate.replace('__VNDEGEN_CONFIG__', JSON.stringify(config));
    const listeners = new Map();
    const dispatched = [];
    const doc = {
        activeElement: null,
        head: { appendChild: () => {} },
        documentElement: { appendChild: () => {} },
        body: { dispatchEvent: (ev) => dispatched.push(ev) },
        querySelector: () => null,
        querySelectorAll: () => [],
        addEventListener: () => {},
        createElement: () => ({}),
    };
    const win = {
        document: doc,
        location: { href: config.startURL, origin: 'null' },
        navigator: {},
        innerWidth: 800,
        innerHeight: 600,
        addEventListener: (k, fn) => listeners.set(k, fn),
        removeEventListener: () => {},
        dispatchEvent: (ev) => dispatched.push(ev),
        open: () => null,
        close: () => {},
        webkit: { messageHandlers: { vndegen: { postMessage: () => {} } } },
        prompt(msg) {
            const prefix = '\u0001vndegen:';
            if (!msg.startsWith(prefix)) return null;
            const req = JSON.parse(msg.slice(prefix.length));
            if (opts.onRequest) {
                const custom = opts.onRequest(req);
                if (custom !== undefined) return JSON.stringify(custom);
            }
            try {
                switch (req.op) {
                    case 'exists':
                        return JSON.stringify({ value: nodeFs.existsSync(req.path) });
                    case 'stat': {
                        const st = nodeFs.statSync(req.path);
                        return JSON.stringify({
                            value: { isFile: st.isFile(), isDirectory: st.isDirectory(), size: st.size, mtimeMs: st.mtimeMs },
                        });
                    }
                    case 'readFile': {
                        const buf = nodeFs.readFileSync(req.path);
                        return JSON.stringify({ value: req.text ? new TextDecoder('utf-8').decode(buf) : buf.toString('base64') });
                    }
                    case 'writeFile': {
                        const data = req.text ? Buffer.from(req.data, 'utf8') : Buffer.from(req.data, 'base64');
                        nodeFs.writeFileSync(req.path, data);
                        return JSON.stringify({ value: null });
                    }
                    case 'mkdir':
                        nodeFs.mkdirSync(req.path, { recursive: !!req.recursive });
                        return JSON.stringify({ value: null });
                    case 'rmdir':
                        nodeFs.rmdirSync(req.path);
                        return JSON.stringify({ value: null });
                    case 'readdir':
                        return JSON.stringify({ value: nodeFs.readdirSync(req.path).sort() });
                    case 'unlink':
                        nodeFs.unlinkSync(req.path);
                        return JSON.stringify({ value: null });
                    default:
                        return JSON.stringify({ error: { code: 'ENOSYS', message: 'unsupported op ' + req.op } });
                }
            } catch (e) {
                return JSON.stringify({ error: { code: e.code || 'EIO', message: e.message } });
            }
        },
    };
    win.window = win;
    win.self = win;
    win.globalThis = win;
    const context = vm.createContext({
        window: win,
        self: win,
        document: doc,
        navigator: win.navigator,
        location: win.location,
        KeyboardEvent: class KeyboardEvent {
            constructor(type, init = {}) {
                this.type = type;
                Object.assign(this, init);
            }
        },
        Event: class Event {
            constructor(type, init = {}) {
                this.type = type;
                Object.assign(this, init);
            }
        },
        WheelEvent: class WheelEvent {
            constructor(type, init = {}) {
                this.type = type;
                Object.assign(this, init);
            }
        },
        HTMLMediaElement: class HTMLMediaElement {
            play() { return Promise.resolve(); }
            get currentTime() { return 0; }
            set currentTime(v) {}
        },
        HTMLElement: class HTMLElement {},
        Element: class Element {},
        Navigator: class Navigator {},
        Document: class Document {},
        performance: { now: () => 0 },
        URL,
        TextEncoder,
        TextDecoder,
        atob,
        btoa,
        setTimeout,
        clearTimeout,
        queueMicrotask,
        Uint8Array,
        ArrayBuffer,
        DataView,
        Map,
        Set,
        Promise,
        Error,
        TypeError,
        RangeError,
        Object,
        Array,
        String,
        Number,
        JSON,
        Date,
        Math,
        console,
    });
    vm.runInContext(source, context, { filename: 'nwjs-shim.js' });
    return { win, dispatched };
}

const root = nodeFs.mkdtempSync(nodePath.join(os.tmpdir(), 'nwjs-shim-test-'));
try {
    let failRead = false;
    const { win, dispatched } = loadShim(root, {
        onRequest(req) {
            if (failRead && req.op === 'readFile') {
                return { error: { code: 'EACCES', message: 'permission denied' } };
            }
        },
    });
    const shimFs = win.require('fs');
    const ShimBuffer = win.Buffer;

    const shimBin = nodePath.join(root, 'shim-bin.dat');
    const nodeBin = nodePath.join(root, 'node-bin.dat');
    const initial = Buffer.from([0x83, 0x5a, 0x00, 0xff]);
    nodeFs.writeFileSync(shimBin, initial);
    nodeFs.writeFileSync(nodeBin, initial);

    shimFs.appendFileSync(shimBin, 'x');
    nodeFs.appendFileSync(nodeBin, 'x');
    assert.deepEqual(nodeFs.readFileSync(shimBin), nodeFs.readFileSync(nodeBin));

    shimFs.appendFileSync(shimBin, ShimBuffer.from([0xfe, 0xed]));
    nodeFs.appendFileSync(nodeBin, Buffer.from([0xfe, 0xed]));
    assert.deepEqual(nodeFs.readFileSync(shimBin), nodeFs.readFileSync(nodeBin));

    const newFile = nodePath.join(root, 'created.dat');
    shimFs.appendFileSync(newFile, 'hello');
    assert.equal(nodeFs.readFileSync(newFile, 'utf8'), 'hello');

    shimFs.appendFileSync(newFile, 42);
    assert.equal(nodeFs.readFileSync(newFile, 'utf8'), 'hello42');

    const beforeFail = nodeFs.readFileSync(shimBin);
    failRead = true;
    assert.throws(() => shimFs.appendFileSync(shimBin, 'wipe'), (e) => e && e.code === 'EACCES');
    failRead = false;
    assert.deepEqual(nodeFs.readFileSync(shimBin), beforeFail);

    const shimPathMod = win.require('path');
    assert.equal(win.require('path/posix'), shimPathMod);
    assert.equal(win.require('path/win32'), shimPathMod);
    assert.equal(win.require('node:path/posix'), shimPathMod);
    assert.equal(win.require.main, undefined);
    for (const sample of ['save.rpgsave', 'a/b.txt', '/save.rpgsave', '/', '']) {
        assert.deepEqual({ ...shimPathMod.parse(sample) }, nodePath.posix.parse(sample), sample);
    }

    for (const hex of ['6869', 'ffd8', '6869z0', 'abc']) {
        assert.deepEqual(Array.from(ShimBuffer.from(hex, 'hex')), Array.from(Buffer.from(hex, 'hex')), hex);
    }
    const hexFile = nodePath.join(root, 'hex.bin');
    shimFs.writeFileSync(hexFile, 'ffd8', 'hex');
    assert.deepEqual(nodeFs.readFileSync(hexFile), Buffer.from('ffd8', 'hex'));

    const sb = ShimBuffer.from('OggS\0\0\0\0', 'latin1');
    const nb = Buffer.from('OggS\0\0\0\0', 'latin1');
    for (const args of [['latin1', 0, 4], ['hex', 1, 3], ['utf8', -2, 2], ['utf8', 0, -1], ['base64', 0, 4]]) {
        assert.equal(sb.toString(...args), nb.toString(...args), JSON.stringify(args));
    }

    const logShim = nodePath.join(root, 'log-shim.txt');
    const logNode = nodePath.join(root, 'log-node.txt');
    shimFs.writeFileSync(logShim, 'line1\n');
    nodeFs.writeFileSync(logNode, 'line1\n');
    shimFs.writeFileSync(logShim, 'line2\n', { flag: 'a' });
    nodeFs.writeFileSync(logNode, 'line2\n', { flag: 'a' });
    assert.equal(nodeFs.readFileSync(logShim, 'utf8'), nodeFs.readFileSync(logNode, 'utf8'));
    failRead = true;
    assert.throws(() => shimFs.writeFileSync(logShim, 'line3\n', { flag: 'a' }), (e) => e && e.code === 'EACCES');
    failRead = false;
    assert.equal(nodeFs.readFileSync(logShim, 'utf8'), 'line1\nline2\n');

    const subDir = nodePath.join(root, 'sub');
    nodeFs.mkdirSync(subDir);
    const shimDirents = shimFs.readdirSync(root, { withFileTypes: true }).map((e) => [e.name, e.isFile(), e.isDirectory()]);
    const nodeDirents = nodeFs.readdirSync(root, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name)).map((e) => [e.name, e.isFile(), e.isDirectory()]);
    assert.deepEqual(shimDirents, nodeDirents);

    dispatched.length = 0;
    win.__vndegen.text('insert', "'-&(% .a");
    const keydowns = dispatched.filter((e) => e.type === 'keydown').map((e) => [e.key, e.keyCode]);
    assert.deepEqual(keydowns, [
        ["'", 222], ['-', 189], ['&', 55], ['(', 57], ['%', 53], [' ', 32], ['.', 190], ['a', 65],
    ]);

    console.log('nwjs-shim: ok');
} finally {
    nodeFs.rmSync(root, { recursive: true, force: true });
}
