import Foundation
import Testing
import WebKit

/// The parts of PIXI 5's video texture that the loop fix wraps.
private let page = """
    <html><body><script>
    var PIXI = (function () {
        function BaseTexture(resource) { this.resource = resource; this.valid = true; this.dirtyId = 0; }
        BaseTexture.prototype.update = function () { this.dirtyId++; };
        function VideoResource(source) { this.source = source; this.uploaded = []; }
        VideoResource.prototype.upload = function (renderer, baseTexture, glTexture, source) {
            this.uploaded.push(source || this.source);
            return true;
        };
        VideoResource.prototype.dispose = function () { this.source = null; };
        return { BaseTexture: BaseTexture, resources: { VideoResource: VideoResource } };
    })();
    </script></body></html>
    """

/// What each test starts from. The video element plays nothing: a test presents each frame, which drawing the video
/// paints in that frame's color, and sets the clock itself. The video is a looping GIF made WebM: three frames of 0.14 s and a last one of 0.28 s, so the file states
/// 0.7 s. WebKit takes such a clip for shorter, and the frames alone suggest 0.56 s.
private let setUp = """
    let now = 1000;
    performance.now = () => now;
    // The file's length is read in the background. Tests wait for that read rather than for a set time, and can hold
    // it back.
    const reads = [];
    let held = null;
    const arrayBuffer = Response.prototype.arrayBuffer;
    Response.prototype.arrayBuffer = function () {
        const read = held ? held.then(() => arrayBuffer.call(this)) : arrayBuffer.call(this);
        reads.push(read);
        return read;
    };
    const lengthRead = async () => {
        for (let tries = 0; !reads.length; tries++) {
            if (tries > 500) throw new Error('the file was never read');
            await new Promise((done) => setTimeout(done, 10));
        }
        await reads[0];
        await new Promise((done) => setTimeout(done, 0));
    };
    const colors = ['#ff0000', '#00ff00', '#0000ff', '#ffff00'];
    const video = document.createElement('video');
    video.loop = true;
    for (const [name, value] of Object.entries({
        videoWidth: 4, videoHeight: 4, paused: false, duration: 0.44, currentSrc: 'data:video/webm;base64,' + clip,
    })) {
        Object.defineProperty(video, name, { value, writable: true });
    }
    let callbacks = [], presented = 0, color = colors[0];
    video.requestVideoFrameCallback = (callback) => callbacks.push(callback);
    const drawImage = CanvasRenderingContext2D.prototype.drawImage;
    CanvasRenderingContext2D.prototype.drawImage = function (source) {
        if (source !== video) return drawImage.apply(this, arguments);
        this.fillStyle = color;
        this.fillRect(0, 0, 4, 4);
    };
    const present = (index, time = index * 0.14) => {
        color = colors[index];
        presented++;
        const due = callbacks;
        callbacks = [];
        for (const callback of due) callback(now, { mediaTime: time, presentedFrames: presented });
    };
    const resource = new PIXI.resources.VideoResource(video);
    const texture = new PIXI.BaseTexture(resource);
    // Like PIXI's renderer, this uploads only when the texture has changed. It returns the shown frame's color.
    let uploadedAt = -1;
    const shown = () => {
        texture.update();
        if (texture.dirtyId !== uploadedAt) {
            uploadedAt = texture.dirtyId;
            resource.upload(null, texture, {});
        }
        const pixel = resource.uploaded[resource.uploaded.length - 1].getContext('2d').getImageData(0, 0, 1, 1).data;
        return colors.indexOf('#' + Array.from(pixel.slice(0, 3), (c) => c.toString(16).padStart(2, '0')).join(''));
    };
    """

@MainActor private func runWithVideo(_ body: String) async throws -> [String: Any] {
    let here = URL(filePath: #filePath).deletingLastPathComponent()
    let clip = try Data(contentsOf: here.appending(path: "Fixtures/gif-loop.webm"))
    let webView = try await rpgMakerPage(html: page, size: CGSize(width: 400, height: 300), ready: "!!window.PIXI")
    let result = try await webView.callAsyncJavaScript(setUp + body, arguments: ["clip": clip.base64EncodedString()],
                                                       contentWorld: .page)
    return try #require(result as? [String: Any])
}

@Test @MainActor func aShortLoopPlaysItsKeptFramesOverTheFilesLength() async throws {
    let values = try await runWithVideo("""
        const changes = [];
        texture.update();
        texture.update();
        changes.push(texture.dirtyId);
        for (const index of [0, 1, 2, 3]) {
            present(index);
            texture.update();
            texture.update();
            changes.push(texture.dirtyId);
            if (index === 0) await lengthRead();
            now += 140;
        }
        // The file lists four frames, so the pass is complete at the fourth, at 0.42 s, before WebKit would stall at
        // its end. The kept frames play from there. The first frame started at 1000 ms.
        const start = 1000;
        const frames = [];
        const at = (ms) => {
            now = start + ms;
            frames.push(shown());
        };
        for (const ms of [430, 600, 699, 710, 850, 990, 1130]) at(ms);
        // The engine stops for two seconds, then goes on one short step later.
        at(3130);
        video.paused = true;
        at(3430);
        video.paused = false;
        at(3530);
        video.playbackRate = 2;
        at(3580);
        const uploads = resource.uploaded.length;
        // The game seeks.
        video.currentTime = 0.3;
        at(3580);
        // A new source starts keeping over, and the old frames are let go.
        const kept = resource.uploaded[resource.uploaded.length - 1];
        video.dispatchEvent(new Event('emptied'));
        texture.update();
        resource.upload(null, texture, {});
        const native = resource.uploaded[resource.uploaded.length - 1] === video;
        return { changes, frames, uploads, native, released: kept.width };
        """)
    // One change for the first update, then one for each presented frame however often the engine updates.
    #expect(values["changes"] as? [Int] == [1, 2, 3, 4, 5])
    // The last frame shows from 0.42 s to the stated 0.7 s, where the next pass starts. After the stop, the clip goes
    // on 0.25 s later. Paused, it holds. At twice the speed, 50 ms moves it 0.1 s. A seek to 0.3 s shows the third
    // frame.
    #expect(values["frames"] as? [Int] == [3, 3, 3, 0, 1, 2, 3, 3, 3, 0, 1, 2])
    // A kept frame is uploaded only when the shown frame changes.
    #expect(values["uploads"] as? Int == 7)
    #expect(values["native"] as? Bool == true)
    #expect(values["released"] as? Int == 0)
}

/// Frames close together at the start, which do not match the file's frame times, so their pass ends where the video
/// wraps. Then a seek while the length is still being read, and a paused session, during which PIXI's own ticker goes
/// on updating the texture.
@Test @MainActor func keptFramesFollowSeeksAndSessionPauses() async throws {
    let values = try await runWithVideo("""
        let release;
        held = new Promise((done) => { release = done; });
        texture.update();
        // Frames at 60 fps, two of them within the first 20 ms.
        for (const index of [0, 1, 2, 3]) {
            present(index, index / 60);
            now += 17;
        }
        present(0, 0);
        // The pass is complete, but the length is not read yet. The game seeks to the third frame.
        video.currentTime = 0.04;
        release();
        await lengthRead();
        const frames = [shown()];
        __vndegen.onPause(true);
        for (let step = 0; step < 10; step++) {
            now += 100;
            frames.push(shown());
        }
        __vndegen.onPause(false);
        now += 15;
        frames.push(shown());
        // The game restarts the clip, then the session pauses for two seconds with no updates at all.
        video.currentTime = 0;
        frames.push(shown());
        __vndegen.onPause(true);
        now += 2000;
        __vndegen.onPause(false);
        now += 10;
        frames.push(shown());
        now += 10;
        frames.push(shown());
        return { frames };
        """)
    // The seek holds through the read, the paused session holds the frame, and 15 ms later the fourth frame is due. A
    // seek to 0 shows the first frame, and after the pause only the 10 ms since it count, then 20 ms.
    #expect(values["frames"] as? [Int] == [2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 0, 0, 1])
}

/// The file's frame times arrive only after the last frame has been kept. The kept frames take over then, without
/// waiting for the video to wrap.
@Test @MainActor func keptFramesTakeOverWhenTheFrameTimesArriveLate() async throws {
    let values = try await runWithVideo("""
        let release;
        held = new Promise((done) => { release = done; });
        texture.update();
        for (const index of [0, 1, 2, 3]) {
            present(index);
            now += 140;
        }
        release();
        await lengthRead();
        const frames = [shown()];
        const kept = resource.uploaded[resource.uploaded.length - 1] !== video;
        for (const step of [200, 100]) {
            now += step;
            frames.push(shown());
        }
        return { frames, kept };
        """)
    // The fourth frame shows from the moment the times arrive, until the next pass starts 0.28 s later.
    #expect(values["frames"] as? [Int] == [3, 3, 0])
    #expect(values["kept"] as? Bool == true)
}

@Test @MainActor func aLoopingWebMReloadsAtItsEndWhileAlphaClipsAndMP4sKeepWebKitsLoop() async throws {
    let values = try await runWithVideo("""
        const make = (url) => {
            const clip = document.createElement('video');
            Object.defineProperty(clip, 'currentSrc', { value: url });
            Object.defineProperty(clip, 'paused', { value: false });
            Object.defineProperty(clip, 'readyState', { value: 4 });
            Object.assign(clip, { loads: 0, heard: 0 });
            // As the real load does, this puts the speed back to the default.
            clip.load = () => { clip.loads++; clip.playbackRate = 1; };
            clip.addEventListener('ended', () => { clip.heard++; });
            return clip;
        };
        const end = (clip) => clip.dispatchEvent(new Event('ended'));
        const state = (clip) => [clip.loop, clip.hasAttribute('loop'), clip.loads, clip.heard].join();

        const webm = make('vndegen://game/movies/clip.webm');
        let engineLoads = 0;
        webm.onloadeddata = () => { engineLoads++; };
        webm.loop = true;
        webm.playbackRate = 0.8;
        end(webm);
        const reloaded = state(webm), speed = webm.playbackRate;
        // The engine's handler stays out of this reload, which a game may stop, and comes back for the next source.
        webm.dispatchEvent(new Event('loadeddata'));
        const engineHeardReload = engineLoads;
        webm.dispatchEvent(new Event('loadeddata'));
        const engineHeardNext = engineLoads;
        // The game clears the property to end the clip, and hears that it ended.
        webm.loop = false;
        end(webm);
        const cleared = state(webm);

        // A game that stops a clip at its very end, with the event on the way, doesn't get it back.
        const stopped = make('vndegen://game/movies/stopped.webm');
        stopped.loop = true;
        stopped.pause();
        end(stopped);
        const stoppedState = state(stopped);

        const mp4 = make('vndegen://game/movies/clip.mp4');
        mp4.loop = true;
        end(mp4);
        // Plugins that set the property on every frame leave WebKit's loop running.
        mp4.loop = true;
        const mp4State = state(mp4);
        // A new source in the same element decides again, and a WebM there gets to reload.
        mp4.dispatchEvent(new Event('emptied'));
        const sourceChanged = state(mp4);

        // A clip the kept-frame path is watching, whose first frame it missed, has nothing to go on with.
        const missed = make('vndegen://game/movies/missed.webm');
        new PIXI.BaseTexture(new PIXI.resources.VideoResource(missed)).update();
        missed.loop = true;
        end(missed);

        window.__vndegen.alphaVideo('vndegen://game/movies/alpha.webm');
        const alpha = make('vndegen://game/movies/alpha.webm');
        alpha.loop = true;
        end(alpha);

        // MoviePicture seeks to 0 as a clip starts, a seek that never finishes in a WebM with Vorbis sound.
        const seeking = make('vndegen://game/movies/seek.webm');
        seeking.currentTime = 0;
        return {
            reloaded, speed, cleared, engineHeardReload, engineHeardNext, mp4: mp4State, sourceChanged,
            stopped: stoppedState, missed: state(missed), alpha: state(alpha), seek: seeking.loads,
        };
        """)
    #expect(values["reloaded"] as? String == "true,false,1,0")
    #expect(values["speed"] as? Double == 0.8)
    #expect(values["cleared"] as? String == "false,false,1,1")
    #expect(values["engineHeardReload"] as? Int == 0)
    #expect(values["engineHeardNext"] as? Int == 1)
    #expect(values["mp4"] as? String == "true,true,0,0")
    #expect(values["sourceChanged"] as? String == "true,false,0,0")
    #expect(values["stopped"] as? String == "true,false,0,0")
    #expect(values["missed"] as? String == "true,false,1,0")
    #expect(values["alpha"] as? String == "true,true,0,0")
    #expect(values["seek"] as? Int == 1)
}

@Test @MainActor func anAlphaClipPlaysItsKeptFramesOverTheFilesLength() async throws {
    let values = try await runWithVideo("""
        window.__vndegen.alphaVideo(video.currentSrc);
        texture.update();
        for (const index of [0, 1, 2, 3]) {
            present(index);
            texture.update();
            if (index === 0) await lengthRead();
            now += 140;
        }
        const frames = [];
        for (const ms of [430, 600, 699, 710, 850, 990, 1130]) {
            now = 1000 + ms;
            frames.push(shown());
        }
        return { frames, kept: resource.uploaded[resource.uploaded.length - 1] !== video };
        """)
    #expect(values["frames"] as? [Int] == [3, 3, 3, 0, 1, 2, 3])
    #expect(values["kept"] as? Bool == true)
}

@Test @MainActor func aKnownAlphaClipLoadsAsQuickTimeTheFirstTime() async throws {
    let values = try await runWithVideo("""
        window.__vndegen.alphaVideo('vndegen://game/movies/alpha.webm');
        const type = (url) => {
            const clip = document.createElement('video'), source = document.createElement('source');
            source.src = url;
            source.type = 'video/webm';
            clip.appendChild(source);
            clip.load();
            return source.type;
        };
        return { alpha: type('vndegen://game/movies/alpha.webm'), opaque: type('vndegen://game/movies/opaque.webm') };
        """)
    #expect(values["alpha"] as? String == "video/quicktime")
    #expect(values["opaque"] as? String == "video/webm")
}

@Test @MainActor func aReplacedClipLeavesItsPictureUntilTheNextOneLoads() async throws {
    let values = try await runWithVideo("""
        const matrix = { clone() { return this; }, append() { return this; } };
        const transform = () => ({ localTransform: matrix, updateLocalTransform() {}, setFromMatrix() {} });
        let drawn = 0, destroyed = 0;
        PIXI.Texture = function (base) { this.baseTexture = base; };
        PIXI.Sprite = class {
            constructor(texture) { Object.assign(this, { texture, transform: transform(), anchor: { copyFrom() {} } }); }
            render() { drawn++; }
            destroy() { destroyed++; this._destroyed = true; }
        };
        window.VWSprite = class {
            constructor(video, loaded) {
                Object.assign(this, { vidTexture: video, loaded, alpha: 1, transform: transform() });
                this.surface = { alpha: 1, anchor: {}, transform: transform() };
            }
            isLoaded() { return this.loaded; }
            isDestroyed() { return !!this.stopped; }
            _textureSource(texture) { return texture; }
            _selfStop() { this.stopped = true; }
        };
        const script = document.createElement('script');
        script.src = 'data:text/javascript,0';
        await new Promise((done) => { script.onload = done; document.head.appendChild(script); });

        const next = { networkState: 2, readyState: 0, currentSrc: '' };
        const old = new VWSprite(video, true), loading = new VWSprite(next, false);
        const children = [old, loading];
        old.parent = { getChildIndex: (child) => children.indexOf(child), addChildAt: (child, at) => children.splice(at, 0, child) };
        window.SceneManager = { _scene: { _vwStorage: { old, loading } } };
        old._selfStop();
        const still = children[0];
        still.render();
        still.render();
        const whileLoading = drawn;
        loading.loaded = true;
        next.readyState = 4;
        still.render();
        await new Promise((done) => setTimeout(done, 20));
        const pixel = still.texture.baseTexture.resource.getContext('2d').getImageData(0, 0, 1, 1).data;

        const last = new VWSprite(video, true);
        last.parent = old.parent;
        children.push(last);
        next.networkState = 3;
        loading.loaded = false;
        last._selfStop();
        const beside = children[children.indexOf(last) - 1];
        const before = drawn;
        beside.render();
        const starting = drawn - before;
        now += 1001;
        beside.render();
        return { whileLoading, starting, after: drawn, destroyed, red: pixel[0], behind: children.indexOf(still) < children.indexOf(old) };
        """)
    #expect(values["whileLoading"] as? Int == 2)
    #expect(values["starting"] as? Int == 1)
    #expect(values["after"] as? Int == 3)
    #expect(values["destroyed"] as? Int == 1)
    #expect(values["red"] as? Int == 255)
    #expect(values["behind"] as? Bool == true)
}

@Test @MainActor func anAlphaClipIsNotDrawnBeforeItsFirstFrame() async throws {
    let values = try await runWithVideo("""
        const url = 'vndegen://game/movies/alpha.webm';
        window.__vndegen.alphaVideo(url);
        const first = [];
        const request = HTMLVideoElement.prototype.requestVideoFrameCallback;
        HTMLVideoElement.prototype.requestVideoFrameCallback = (callback) => first.push(callback);
        const alpha = document.createElement('video');
        HTMLVideoElement.prototype.requestVideoFrameCallback = request;
        for (const [name, value] of Object.entries({ videoWidth: 4, videoHeight: 4, paused: false, currentSrc: url })) {
            Object.defineProperty(alpha, name, { value });
        }
        alpha.requestVideoFrameCallback = () => {};
        let draws = 0;
        CanvasRenderingContext2D.prototype.drawImage = (source) => { if (source === alpha) draws++; };
        const gl = document.createElement('canvas').getContext('webgl');
        gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
        const upload = () => gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, alpha);
        upload();
        const before = draws;
        first.forEach((callback) => callback());
        upload();
        return { before, after: draws };
        """)
    #expect(values["before"] as? Int == 0)
    #expect(values["after"] as? Int == 1)
}

@Test @MainActor func aMapWaitsForItsClipsAndHandsThemOverLoaded() async throws {
    let values = try await runWithVideo("""
        const VideoResource = PIXI.resources.VideoResource;
        const PIXI5 = { BaseTexture: PIXI.BaseTexture, resources: { VideoResource, INSTALLED: [VideoResource] } };
        window.PIXI = PIXI5;
        window.fetch = async (url) => ({ ok: !url.includes('missing') });
        const made = [], create = document.createElement;
        document.createElement = function (name) {
            const element = create.apply(this, arguments);
            if (name === 'video') {
                made.push(element);
                element.load = () => {};
                Object.defineProperty(element, 'readyState', { value: 0, writable: true });
            }
            return element;
        };
        window.DataManager = { onLoad() {} };
        window.Scene_Map = class { isReady() { return true; } };
        const script = document.createElement('script');
        script.src = 'data:text/javascript,0';
        await new Promise((done) => { script.onload = done; document.head.appendChild(script); });
        const show = (id) => ({ code: 357, parameters: ['PKD_VPlayer', 'ShowVAnim', '', { id }] });
        const map = (...ids) => ({ data: [], events: [null, { pages: [{ list: ids.map(show) }] }] });
        const settle = () => new Promise((done) => setTimeout(done, 20));

        DataManager.onLoad(map('one', 'two', 'two', 'two', 'missing'));
        await settle();
        const count = made.length, scene = new Scene_Map(), loading = scene.isReady();
        made.forEach((clip) => { clip.readyState = 4; });
        const ready = scene.isReady();
        const take = (id) => new PIXI5.resources.INSTALLED[0]('movies/' + id + '.webm').source;
        const first = take('two'), second = take('two'), third = take('two');
        await settle();
        const refilled = made.length, again = scene.isReady();
        DataManager.onLoad(map('three'));
        await settle();
        const stuck = scene.isReady();
        now += 5001;
        return {
            count, loading, ready, refilled, again, stuck, late: scene.isReady(), dropped: made[0].childElementCount,
            taken: made.includes(first) && made.includes(second) && first !== second, third,
        };
        """)
    #expect(values["count"] as? Int == 3)
    #expect(values["loading"] as? Bool == false)
    #expect(values["ready"] as? Bool == true)
    #expect(values["taken"] as? Bool == true)
    #expect(values["third"] as? String == "movies/two.webm")
    #expect(values["refilled"] as? Int == 5)
    #expect(values["again"] as? Bool == true)
    #expect(values["dropped"] as? Int == 0)
    #expect(values["stuck"] as? Bool == false)
    #expect(values["late"] as? Bool == true)
}

@Test @MainActor func aDirectSrcAlphaClipLoadsAsQuickTimeAndValidatesBeforePluginListeners() async throws {
    let values = try await runWithVideo("""
        const url = 'vndegen://game/movies/direct.webm';
        window.__vndegen.alphaVideo(url);
        const direct = document.createElement('video');
        direct.src = url;
        direct.load();
        const source = direct.querySelector('source');
        const directAttr = direct.hasAttribute('src');
        const sourceType = source ? source.type : null;

        class Resource {
            constructor(src) {
                this.source = src;
                this.valid = false;
                this._onCanPlay = this._onCanPlay.bind(this);
            }
            load() {
                this.source.addEventListener('canplay', this._onCanPlay);
                this.source.addEventListener('canplaythrough', this._onCanPlay);
            }
            _onCanPlay() {
                this.source.removeEventListener('canplay', this._onCanPlay);
                this.source.removeEventListener('canplaythrough', this._onCanPlay);
                this.valid = this.source.videoWidth > 0 && this.source.videoHeight > 0;
            }
        }
        window.PIXI = { BaseTexture: PIXI.BaseTexture, resources: { VideoResource: Resource } };
        const el = document.createElement('video');
        let w = 0, h = 0;
        Object.defineProperty(el, 'videoWidth', { get: () => w });
        Object.defineProperty(el, 'videoHeight', { get: () => h });
        let validInPlugin = null;
        const vr = new Resource(el);
        el.addEventListener('canplaythrough', () => { validInPlugin = vr.valid; });
        vr.load();
        el.dispatchEvent(new Event('canplay'));
        const afterZero = vr.valid;
        w = 1240; h = 1754;
        el.dispatchEvent(new Event('canplaythrough'));
        return { directAttr, sourceType, afterZero, validInPlugin, finalValid: vr.valid };
        """)
    #expect(values["directAttr"] as? Bool == false)
    #expect(values["sourceType"] as? String == "video/quicktime")
    #expect(values["afterZero"] as? Bool == false)
    #expect(values["validInPlugin"] as? Bool == true)
    #expect(values["finalValid"] as? Bool == true)
}

@Test @MainActor func aPausedAlphaClipIsNotDrawnBeforeItsFirstFrame() async throws {
    let values = try await runWithVideo("""
        const url = 'vndegen://game/movies/paused-alpha.webm';
        window.__vndegen.alphaVideo(url);
        const first = [];
        const request = HTMLVideoElement.prototype.requestVideoFrameCallback;
        HTMLVideoElement.prototype.requestVideoFrameCallback = (callback) => first.push(callback);
        const alpha = document.createElement('video');
        HTMLVideoElement.prototype.requestVideoFrameCallback = request;
        for (const [name, value] of Object.entries({ videoWidth: 4, videoHeight: 4, paused: true, currentSrc: url })) {
            Object.defineProperty(alpha, name, { value });
        }
        alpha.requestVideoFrameCallback = () => {};
        let draws = 0;
        CanvasRenderingContext2D.prototype.drawImage = (source) => { if (source === alpha) draws++; };
        const gl = document.createElement('canvas').getContext('webgl');
        gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
        const upload = () => gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, alpha);
        upload();
        const before = draws;
        first.forEach((callback) => callback());
        upload();
        return { before, after: draws };
        """)
    #expect(values["before"] as? Int == 0)
    #expect(values["after"] as? Int == 1)
}

@Test @MainActor func moviePictureAndNijiLeaveStillsWhileNextClipLoads() async throws {
    let values = try await runWithVideo("""
        let drawn = 0, destroyed = 0;
        const vec = () => ({ x: 0, y: 0, set(x, y) { this.x = x; this.y = y; }, copyFrom(other) { this.x = other.x; this.y = other.y; } });
        PIXI.Texture = function (base) { this.baseTexture = base; };
        PIXI.Sprite = class {
            constructor(texture) {
                Object.assign(this, { texture, position: vec(), scale: vec(), pivot: vec(), anchor: vec(), rotation: 0, alpha: 1, visible: true, renderable: true });
            }
            render() { drawn++; }
            destroy() { destroyed++; this._destroyed = true; }
        };
        window.Sprite_Picture = class extends PIXI.Sprite {
            destroyVideo() { this.bitmap = null; }
        };
        window.Spriteset_Base = class {
            removeVideo(sprite) {
                const i = this._videosContainer.children.indexOf(sprite);
                if (i >= 0) this._videosContainer.children.splice(i, 1);
            }
        };
        const script = document.createElement('script');
        script.src = 'data:text/javascript,0';
        await new Promise((done) => { script.onload = done; document.head.appendChild(script); });

        const makeParent = (items) => ({
            children: items,
            getChildIndex: (child) => items.indexOf(child),
            addChildAt: (child, at) => items.splice(at, 0, child),
        });
        const nextVideo = { networkState: 2, readyState: 0, currentSrc: '' };
        const pic = new Sprite_Picture();
        pic.bitmap = { _video: video, isReady: () => true };
        const nextPic = new Sprite_Picture();
        nextPic.bitmap = { _video: nextVideo, isReady: () => false };
        const pics = [pic, nextPic];
        const picParent = makeParent(pics);
        pic.parent = picParent;

        const nijiOld = new PIXI.Sprite();
        nijiOld._source = video;
        const nijiNext = new PIXI.Sprite();
        nijiNext._loaded = false;
        nijiNext._source = nextVideo;
        const nijiList = [nijiOld];
        const nijiParent = makeParent(nijiList);
        nijiOld.parent = nijiParent;
        const spriteset = new Spriteset_Base();
        spriteset._pictureContainer = picParent;
        spriteset._videosContainer = nijiParent;
        window.SceneManager = { _scene: { _spriteset: spriteset } };
        window.Niji = { videoMap: { slot: nijiNext } };

        pic.destroyVideo();
        const picStill = pics[0];
        picStill.render();
        const picWhileLoading = drawn;

        spriteset.removeVideo(nijiOld);
        const nijiStill = nijiList[0];
        nijiStill.render();
        const nijiWhileLoading = drawn;

        nextPic.bitmap.isReady = () => true;
        nijiNext._loaded = true;
        nextVideo.readyState = 4;
        picStill.render();
        nijiStill.render();
        await new Promise((done) => setTimeout(done, 20));
        return { picWhileLoading, nijiWhileLoading, after: drawn, destroyed };
        """)
    #expect(values["picWhileLoading"] as? Int == 1)
    #expect(values["nijiWhileLoading"] as? Int == 2)
    #expect(values["after"] as? Int == 2)
    #expect(values["destroyed"] as? Int == 2)
}

@Test @MainActor func pixi4VideoBaseTextureUsesKeptFrames() async throws {
    let values = try await runWithVideo("""
        function VideoBaseTexture(source) {
            this.source = source;
            this.hasLoaded = true;
            this.realWidth = 4;
            this.realHeight = 4;
            this.updates = 0;
        }
        VideoBaseTexture.prototype.update = function () { this.updates++; };
        VideoBaseTexture.prototype.destroy = function () { this.destroyed = true; };
        window.PIXI = { VideoBaseTexture };

        const vbt = new VideoBaseTexture(video);
        const gl = document.createElement('canvas').getContext('webgl');
        gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
        const uploaded = [];
        const orig = WebGLRenderingContext.prototype.texImage2D;
        vbt.update();
        for (const index of [0, 1, 2, 3]) {
            present(index);
            vbt.update();
            if (index === 0) await lengthRead();
            now += 140;
        }
        const beforeCount = vbt.updates;
        vbt.update();
        const sameTickCount = vbt.updates;
        now = 1710;
        vbt.update();
        const wrappedCount = vbt.updates;
        vbt.destroy();
        return { beforeCount, sameTickCount, wrappedCount };
        """)
    #expect(values["beforeCount"] as? Int == 5)
    #expect(values["sameTickCount"] as? Int == 5)
    #expect(values["wrappedCount"] as? Int == 6)
}
