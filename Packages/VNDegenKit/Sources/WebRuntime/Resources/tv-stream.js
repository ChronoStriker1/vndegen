(() => {
    'use strict';

    const workerSource = () => {
        let socket = null;
        let encoder = null;
        let size = '';
        let bitrate = 0;
        let needsKey = true;
        let needsBlack = true;
        let inFlight = 0;
        const clock = () => performance.timeOrigin + performance.now();
        let origin = 0;
        const latency = [];

        const packet = (kind, stream, stamp, bytes) => {
            const data = new Uint8Array(12 + bytes);
            const view = new DataView(data.buffer);
            view.setUint8(0, kind);
            view.setUint8(1, stream);
            view.setFloat64(4, stamp, true);
            return data;
        };

        const output = (chunk) => {
            const data = packet(1, 0, chunk.timestamp / 1000, chunk.byteLength);
            chunk.copyTo(data.subarray(12));
            if (socket && socket.readyState === 1) socket.send(data);
        };

        const fail = (message) => {
            postMessage({ failed: String(message) });
            close();
        };

        const encode = (frame) => {
            if (!socket || socket.readyState !== 1 || inFlight > 5 || encoder && encoder.encodeQueueSize > 2) {
                frame.close();
                return;
            }
            if (needsBlack) {
                needsBlack = false;
                const canvas = new OffscreenCanvas(frame.displayWidth, frame.displayHeight);
                canvas.getContext('2d', { alpha: false }).fillRect(0, 0, canvas.width, canvas.height);
                encode(new VideoFrame(canvas, { timestamp: frame.timestamp - 1000 }));
            }
            const next = frame.displayWidth + 'x' + frame.displayHeight;
            if (!encoder || next !== size) {
                size = next;
                if (!encoder) encoder = new VideoEncoder({ output, error: fail });
                encoder.configure({
                    codec: 'avc1.42002a', width: frame.displayWidth, height: frame.displayHeight,
                    bitrate, framerate: 60, latencyMode: 'realtime', avc: { format: 'annexb' },
                });
                needsKey = true;
            }
            inFlight++;
            encoder.encode(frame, { keyFrame: needsKey });
            needsKey = false;
            frame.close();
        };

        const audio = (stream, samples) => {
            if (!socket || socket.readyState !== 1 || socket.bufferedAmount > 65536) return;
            const data = packet(2, stream, 0, samples.byteLength);
            data.set(new Uint8Array(samples), 12);
            socket.send(data);
        };

        onmessage = ({ data }) => {
            if (data.frame) return encode(data.frame);
            if (data.port) {
                const { stream, rate, port } = data;
                port.onmessage = (event) => audio(stream, event.data);
                const announce = () => socket.send(JSON.stringify({ audio: { stream, rate } }));
                if (socket.readyState === 1) announce();
                else socket.addEventListener('open', announce);
                return;
            }
            origin = data.origin;
            bitrate = data.bitrate;
            socket = new WebSocket(data.url);
            socket.binaryType = 'arraybuffer';
            socket.addEventListener('open', () => {
                socket.send(JSON.stringify({ clock: clock() - origin }));
                postMessage({ connected: true });
            });
            socket.addEventListener('close', () => fail('closed'));
            socket.addEventListener('message', (event) => {
                const { sent } = JSON.parse(event.data);
                inFlight = Math.max(0, inFlight - 1);
                latency.push(clock() - origin - sent);
                if (latency.length < 300) return;
                latency.sort((a, b) => a - b);
                postMessage({ latency: { median: latency[150], p95: latency[285], max: latency[299] }, size });
                latency.length = 0;
            });
        };
    };

    const workletSource = `
        registerProcessor('vndegen-tv', class extends AudioWorkletProcessor {
            constructor() {
                super();
                this.samples = new Int16Array(512);
                this.length = 0;
                this.port.onmessage = ({ data }) => { this.out = data; };
            }
            process([input]) {
                const left = input[0];
                const right = input[1] || left;
                const count = left ? left.length : 128;
                for (let i = 0; i < count; i++) {
                    this.samples[this.length++] = left ? Math.max(-1, Math.min(1, left[i])) * 32767 : 0;
                    this.samples[this.length++] = left ? Math.max(-1, Math.min(1, right[i])) * 32767 : 0;
                    if (this.length === this.samples.length) {
                        if (this.out) this.out.postMessage(this.samples.buffer, [this.samples.buffer]);
                        this.samples = new Int16Array(512);
                        this.length = 0;
                    }
                }
                return true;
            }
        });`;

    const objectURL = (source) => URL.createObjectURL(new Blob([source], { type: 'text/javascript' }));

    const visible = (element, rect) => {
        if (!rect.width || !rect.height || !(element.videoWidth || element.width)) return false;
        const style = getComputedStyle(element);
        return style.visibility !== 'hidden' && style.display !== 'none' && Number(style.opacity) > 0;
    };

    const start = ({ url, bitrate = 20e6, pointer = false }) => {
        stop();
        const native = window.requestAnimationFrame;
        const cancel = window.cancelAnimationFrame;
        const worker = new Worker(objectURL('(' + workerSource + ')()'));
        const report = (message) => { try { window.webkit.messageHandlers.vndegen.postMessage({ tv: message }); } catch (e) {} };
        const origin = performance.timeOrigin + performance.now();
        const composite = document.createElement('canvas');
        const context = composite.getContext('2d', { alpha: false, desynchronized: true });
        const taps = [];
        let streams = 0;
        let layers = [];
        let checked = 0;
        let waiting = new Set();
        let due = new Set();
        let frameTime = 0;
        let connected = false;
        let last = 0;
        const mouse = { x: innerWidth / 2, y: innerHeight / 2 };
        const moved = (event) => { mouse.x = event.clientX; mouse.y = event.clientY; };

        const findLayers = () => {
            const found = [...document.querySelectorAll('canvas, video')]
                .map((element) => ({ element, rect: element.getBoundingClientRect(), z: Number(getComputedStyle(element).zIndex) || 0 }))
                .filter(({ element, rect }) => visible(element, rect));
            layers = found.map((layer, order) => ({ ...layer, order })).sort((a, b) => a.z - b.z || a.order - b.order);
        };

        const capture = () => {
            if (!connected) return;
            const now = performance.timeOrigin + performance.now() - origin;
            if (now - last < 12) return;
            if (now - checked > 500 || layers.some(({ element }) => !element.isConnected)) {
                checked = now;
                findLayers();
            }
            if (!layers.length) return;
            let source = layers[0].element;
            for (const { element } of layers) {
                if (element.tagName === 'CANVAS' && (source.tagName !== 'CANVAS' || element.width * element.height > source.width * source.height)) source = element;
            }
            const base = layers.find(({ element }) => element === source).rect;
            const width = source.videoWidth || source.width;
            const height = source.videoHeight || source.height;
            if (layers.length > 1 || pointer || width % 2 || height % 2) {
                const even = [width & ~1, height & ~1];
                if (composite.width !== even[0] || composite.height !== even[1]) [composite.width, composite.height] = even;
                const x = even[0] / base.width;
                const y = even[1] / base.height;
                context.fillStyle = '#000';
                context.fillRect(0, 0, even[0], even[1]);
                for (const { element, rect } of layers) {
                    try { context.drawImage(element, (rect.left - base.left) * x, (rect.top - base.top) * y, rect.width * x, rect.height * y); } catch (e) {}
                }
                if (pointer) drawPointer((mouse.x - base.left) * x, (mouse.y - base.top) * y, even[1] / 720);
                source = composite;
            }
            last = now;
            const frame = new VideoFrame(source, { timestamp: Math.round(now * 1000) });
            worker.postMessage({ frame }, [frame]);
        };

        const drawPointer = (x, y, scale) => {
            context.save();
            context.translate(x, y);
            context.scale(scale, scale);
            context.beginPath();
            for (const [px, py] of [[0, 0], [0, 26], [6, 20], [11, 31], [15, 29], [10, 18], [18, 18]]) context.lineTo(px, py);
            context.closePath();
            context.fillStyle = '#fff';
            context.strokeStyle = '#000';
            context.lineWidth = 2;
            context.fill();
            context.stroke();
            context.restore();
        };

        const captureIdle = setInterval(() => {
            if (!frameTime) native.call(window, capture);
        }, 100);

        const tap = async (audio, output, speakers) => {
            const module = objectURL(workletSource);
            try {
                await audio.audioWorklet.addModule(module);
            } catch (e) {
                return report({ failed: 'audio ' + e });
            } finally {
                URL.revokeObjectURL(module);
            }
            if (session !== api) return;
            const node = new AudioWorkletNode(audio, 'vndegen-tv', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2], channelCount: 2, channelCountMode: 'explicit' });
            const { port1, port2 } = new MessageChannel();
            node.port.postMessage(port1, [port1]);
            worker.postMessage({ stream: streams++, rate: audio.sampleRate, port: port2 }, [port2]);
            output.connect(node);
            speakers.disconnect(output);
            speakers.connect(node);
            taps.push(() => {
                output.disconnect(node);
                node.disconnect();
                speakers.connect(output);
            });
        };

        worker.onmessage = ({ data }) => {
            if (data.connected) {
                connected = true;
                if (window.__vndegenAudio) window.__vndegenAudio.tap(tap);
            }
            report(data);
            if (data.failed) stop();
        };
        worker.onerror = (event) => { report({ failed: event.message }); stop(); };
        window.requestAnimationFrame = (callback) => {
            const id = native.call(window, (time) => {
                if (time !== frameTime) {
                    frameTime = time;
                    due = waiting;
                    waiting = new Set();
                }
                due.delete(id);
                try {
                    callback(time);
                } finally {
                    if (!due.size) capture();
                }
            });
            waiting.add(id);
            return id;
        };
        window.cancelAnimationFrame = (id) => {
            waiting.delete(id);
            due.delete(id);
            cancel.call(window, id);
        };
        addEventListener('mousemove', moved, true);
        addEventListener('pointermove', moved, true);
        const api = {
            set pointer(shows) { pointer = shows; },
            stop() {
                window.requestAnimationFrame = native;
                window.cancelAnimationFrame = cancel;
                removeEventListener('mousemove', moved, true);
                removeEventListener('pointermove', moved, true);
                clearInterval(captureIdle);
                if (window.__vndegenAudio) window.__vndegenAudio.tap(null);
                taps.splice(0).forEach((untap) => untap());
                worker.terminate();
            },
        };
        session = api;
        worker.postMessage({ url, bitrate, origin });
    };

    let session = null;
    const stop = () => {
        const ended = session;
        session = null;
        if (ended) ended.stop();
    };

    window.__vndegenTV = { start, stop, set pointer(shows) { if (session) session.pointer = shows; } };
})();
