// RPG Maker MV and MZ additions to the NW.js shim. Injected at document start, right after it.
(function () {
    'use strict';

    // WebKit says it can play Ogg Vorbis, but its decodeAudioData rejects every Ogg file, so the engine would fail on
    // its first sound. Saying no makes MZ decode with its bundled VorbisDecoder and MV pick its .m4a files instead. An
    // MV game that ships no .m4a files gets the shared Ogg decoder (ogg-vorbis.js), which decodes Ogg in decodeAudioData,
    // so MV keeps asking for .ogg.
    if (!window.__vndegen.decodesOgg) {
        const canPlayType = HTMLMediaElement.prototype.canPlayType;
        HTMLMediaElement.prototype.canPlayType = function (type) {
            return /^audio\/ogg/i.test(String(type)) ? '' : canPlayType.call(this, type);
        };
    }

    // NW.js decodes audio itself, so desktop MZ never runs its bundled VorbisDecoder. Here every sound goes through it,
    // and its faults stopped games on the error screen with "RangeError: length cannot be negative". They are handled
    // below once a class shaped like MZ's decoder appears. The check runs after every script loads, so a renamed or
    // cache-busted decoder file is caught too. MZ makes its first decoder when the first sound plays, long after the
    // decoder's file has loaded.
    const patched = new WeakSet();
    document.addEventListener('load', () => {
        if (typeof WebAudio === 'function' && !patched.has(WebAudio) && typeof WebAudio.prototype._onFetch === 'function'
            && typeof WebAudio.prototype._updateBuffer === 'function') {
            finishFetches(WebAudio);
            patched.add(WebAudio);
        }
        if (typeof VorbisDecoder !== 'function' || patched.has(VorbisDecoder) || !VorbisDecoder.worker
            || typeof VorbisDecoder.prototype.send !== 'function' || typeof VorbisDecoder.prototype.destroy !== 'function') return;
        try {
            numberWithoutRepeats(VorbisDecoder);
        } catch (e) {
            return;
        }
        decodeOtherFormatsInWebKit(VorbisDecoder);
        VorbisDecoder.worker.addEventListener('error', (event) => {
            // MZ stops the game on any uncaught error, and an error in the decoder's worker reaches the page as one.
            // The game goes on instead. The sound being decoded plays at most what was decoded before the error, and
            // what waits for it to end can wait on, such as background music paused for a music effect.
            event.preventDefault();
            console.warn('Ogg decoder: ' + event.message);
        });
        patched.add(VorbisDecoder);
    }, true);

    // Input reads keys and the gamepad as state once per engine update, so a key that went down and up between two
    // updates never counted, and neither did a press that came right after a release. Battles on an iPad simulator ran
    // at about 25 frames a second with two updates per frame, and about a fifth of Enter taps at 12 a second were
    // lost. Key handlers still run as each key event arrives, with every key as it is at that moment, so the engine and
    // its plugins see each event when it happens and can cancel it. What changes is when the button state they set
    // reaches an update: a change to a button whose last change no update has read yet waits for the next update, so
    // every press is down for at least one update and up before the next. A waiting release lets go only if no gamepad
    // button holds the same button. Input.clear drops the changes still waiting, as it drops the button state they
    // would have set. The NW.js shim does the same for the gamepad.
    //
    // VisuMZ's Core Engine, which many MZ games use, stops reading the gamepad for Input.keyRepeatWait frames (0.4 s)
    // after every Input.clear, so that a button held through the clear does not press again. Plugins clear input often:
    // VisuMZ's QTE system clears it as each timed attack starts and on each hit, so every gamepad press in the next
    // 0.4 s was lost, and the touch gamepad and controllers, which reach the game as a gamepad, could not land a chain
    // of timed hits that keyboard and touch players could. Here a clear that starts such a wait ends it at once. New
    // presses count at once, and a button held through the clear stays held and acts again when the wait would have
    // ended, as it did with the wait, so a held direction still scrolls a menu.
    //
    // Plugins replace these methods as they load, so each is wrapped again after every script loads, and the wrappers
    // nest. Only the outermost one acts. Input binds its key handlers when the game starts, after its plugins have
    // loaded.
    const wrapped = new WeakSet();
    // Per button, such as 'ok', with changes waiting: the state updates read now, and the states waiting to follow
    // it. Also the buttons whose last change has reached Input with no update reading it yet.
    const waiting = new Map(), buttonChanged = new Set();
    // Key events already handled by an outer wrapper, which inner ones pass straight on.
    const routed = new WeakSet();
    let updating = 0;
    function wrap(input, name, make) {
        const original = input[name];
        if (typeof original !== 'function' || wrapped.has(original)) return;
        input[name] = make(original);
        wrapped.add(input[name]);
    }
    function padHolds(input, name) {
        return (input._gamepadStates || []).some((pad) => !!pad && pad.some((down, index) => down
            && input.gamepadMapper && input.gamepadMapper[index] === name));
    }
    function keyEvent(handler, input, event) {
        if (routed.has(event)) return handler.call(input, event);
        routed.add(event);
        const name = input.keyMapper && input.keyMapper[event.keyCode];
        const state = input._currentState;
        if (!name || !state) return handler.call(input, event);
        // Handlers see each button as it is now, then updates see what they have not read yet.
        for (const [button, queue] of waiting) state[button] = queue.states[queue.states.length - 1];
        const before = !!state[name];
        let result;
        try {
            result = handler.call(input, event);
        } finally {
            // A handler that cleared Input, as MZ does for Num Lock, left nothing waiting.
            if (input._currentState === state) {
                const after = !!state[name];
                const queue = waiting.get(name);
                if (after !== before) {
                    if (queue) queue.states.push(after);
                    else if (buttonChanged.has(name)) waiting.set(name, { shown: before, states: [after] });
                    else buttonChanged.add(name);
                }
                for (const [button, queue] of waiting) state[button] = queue.shown;
            }
        }
        return result;
    }
    document.addEventListener('load', () => {
        const input = window.Input;
        if (!input) return;
        wrap(input, 'update', (update) => function () {
            if (updating++ === 0 && this._currentState) {
                for (const [name, queue] of waiting) {
                    if (buttonChanged.has(name)) continue;
                    queue.shown = queue.states.shift() || padHolds(this, name);
                    this._currentState[name] = queue.shown;
                    if (!queue.states.length) waiting.delete(name);
                    buttonChanged.add(name);
                }
            }
            try {
                return update.apply(this, arguments);
            } finally {
                if (--updating === 0) buttonChanged.clear();
            }
        });
        wrap(input, '_onKeyDown', (onKeyDown) => function (event) { return keyEvent(onKeyDown, this, event); });
        wrap(input, '_onKeyUp', (onKeyUp) => function (event) { return keyEvent(onKeyUp, this, event); });
        wrap(input, 'clear', (clear) => function () {
            waiting.clear();
            buttonChanged.clear();
            const held = (this._gamepadStates || []).map((state) => (state ? state.slice() : state));
            const result = clear.apply(this, arguments);
            const wait = this._gamepadWait;
            if (wait > 0 && this.gamepadMapper && this._currentState && this._previousState) {
                this._gamepadWait = 0;
                this._gamepadStates = held;
                for (const state of held) {
                    (state || []).forEach((down, index) => {
                        const name = this.gamepadMapper[index];
                        if (!down || !name) return;
                        this._currentState[name] = this._previousState[name] = true;
                        // Input counts _pressedTime up while the latest button is held and presses it at 0, the
                        // update after the wait's last one, as the Core Engine's next read of the gamepad would.
                        this._latestButton = name;
                        this._pressedTime = -wait - 1;
                    });
                }
            }
            return result;
        });
    }, true);

    const touchesWaiting = [], touchesHeld = [];
    let touchInput = null;
    function touchesCanvas(event) {
        const graphics = window.Graphics;
        return !!graphics && Array.from(event.changedTouches || []).some((touch) => graphics.isInsideCanvas(
            graphics.pageToCanvasX(touch.pageX), graphics.pageToCanvasY(touch.pageY)));
    }
    document.addEventListener('load', () => {
        const touch = window.TouchInput;
        if (!touch || touch === touchInput || typeof touch.update !== 'function' || typeof touch.clear !== 'function'
            || typeof touch._onTouchStart !== 'function') return;
        touchInput = touch;
        for (const name of ['_onTouchStart', '_onTouchMove', '_onTouchEnd', '_onTouchCancel']) {
            const handler = touch[name];
            if (typeof handler !== 'function') continue;
            touch[name] = function (event) {
                if (name === '_onTouchStart' && (touchesCanvas(event) || window.cordova || window.navigator.standalone)) {
                    event.preventDefault();
                }
                touchesWaiting.push(() => handler.call(this, event));
            };
        }
        const update = touch.update, clear = touch.clear;
        touch.update = function () {
            const ready = touchesHeld.splice(0, touchesHeld.length, ...touchesWaiting.splice(0));
            for (const run of ready) run();
            return update.apply(this, arguments);
        };
        touch.clear = function () {
            touchesWaiting.length = 0;
            touchesHeld.length = 0;
            return clear.apply(this, arguments);
        };
    }, true);

    // MZ's _onFetch tells the decoder a sound has finished loading only when chunks are left over at the end. When
    // _updateBufferOnFetch has just passed the last one on, the decoder never hears it: an Ogg decoder stays open with
    // its last seconds undecoded, and a sound decoded in WebKit, which waits for the whole file, never plays. At the end
    // of a fetch with nothing left over, this passes the complete data on once more, as MZ does when something is left.
    function finishFetches(Audio) {
        const onFetch = Audio.prototype._onFetch;
        Audio.prototype._onFetch = function (response) {
            const body = response.ok && response.body;
            if (body) {
                // The response goes on unchanged, for plugins that override _onFetch too. Only its reader is wrapped.
                const getReader = body.getReader;
                const wrapped = (...args) => {
                    const reader = getReader.apply(body, args);
                    const read = reader.read.bind(reader);
                    reader.read = () => read().then((chunk) => {
                        if (chunk.done && !this._isLoaded && this._fetchedSize === 0 && this._data) {
                            this._isLoaded = true;
                            this._updateBuffer();
                            this._data = null;
                        }
                        return chunk;
                    });
                    return reader;
                };
                body.getReader = wrapped;
            }
            return onFetch.call(this, response);
        };
    }

    // The decoder numbers decoders 0 to 999 and then starts over. Its worker keeps each decoder's state under its number
    // until the page destroys it, and hands the next decoder with that number the old state. A track whose last chunk of
    // a slow load came through _updateBufferOnFetch never tells its decoder it has finished, so that state stays open
    // while the track plays, and a thousand sounds later a new sound's bytes were read from past their end. Numbers that
    // never repeat keep every decoder to its own state. The constructor assigns the counter modulo 1000 and then
    // increments it, so only increments are taken.
    function numberWithoutRepeats(Decoder) {
        let next = Decoder.id || 0;
        Object.defineProperty(Decoder, 'id', {
            configurable: true,
            get: () => next,
            set: (value) => { if (value > next) next = value; },
        });
    }

    // Games ship WAV and MP3 files under .ogg names, which Chromium decodes by their content. The decoder cannot open
    // them, goes on as if it had, and reads offsets from whatever memory that leaves. Data that does not start with
    // Ogg's capture pattern goes to WebKit's decodeAudioData once it has all loaded, and never to the worker.
    function decodeOtherFormatsInWebKit(Decoder) {
        const send = Decoder.prototype.send;
        Decoder.prototype.send = function (arrayBuffer, isLoaded) {
            if (this.vndegenNative === undefined) {
                const head = new Uint8Array(arrayBuffer, 0, Math.min(4, arrayBuffer.byteLength));
                this.vndegenNative = !(head[0] === 0x4f && head[1] === 0x67 && head[2] === 0x67 && head[3] === 0x53)
                    && !!this.context && typeof this.decodeHandler === 'function' && typeof this.errorHandler === 'function';
            }
            if (!this.vndegenNative) return send.apply(this, arguments);
            if (!isLoaded || this.vndegenDecoding) return;
            this.vndegenDecoding = true;
            // A destroyed decoder has left Decoder.instances, and its sound wants nothing more.
            const current = () => Decoder.instances && Decoder.instances[this.id] === this;
            this.context.decodeAudioData(arrayBuffer.slice(0)).then(
                (buffer) => { if (current()) this.decodeHandler(buffer); },
                () => { if (current()) this.errorHandler(); });
        };
    }

    // Reports once which renderer the engine got, so a fall back to PIXI's canvas renderer shows up in the app log.
    // MZ keeps it at Graphics._app.renderer, MV at Graphics._renderer. PIXI's WEBGL renderer type is 1.
    function reportRenderer(attempt) {
        const graphics = window.Graphics;
        const renderer = graphics && ((graphics._app && graphics._app.renderer) || graphics._renderer);
        if (!renderer) {
            if (attempt < 60) setTimeout(() => reportRenderer(attempt + 1), 500);
            return;
        }
        const gl = renderer.gl;
        const info = {
            renderer: renderer.type === 1 ? 'webgl' : 'canvas',
            webglVersion: gl ? (typeof WebGL2RenderingContext !== 'undefined' && gl instanceof WebGL2RenderingContext ? 2 : 1) : 0,
            gpu: gl ? gl.getParameter(gl.RENDERER) : null,
            resolution: renderer.resolution,
        };
        (info.renderer === 'webgl' ? console.info : console.error)('vndegen renderer ' + JSON.stringify(info));
    }
    window.addEventListener('load', () => reportRenderer(0));

    // pixi-filters' tilt-shift takes window.innerWidth and innerHeight, read once when the filter is made, as the size
    // of what it blurs, and blurs more the further a pixel is from its sharp band in that size. NW.js opens the window
    // at the game's resolution, which is what games are tuned for. Here the window is the whole view, so on an iPad the
    // blur spread over half the game, the more so when the game started in portrait. This uses the game's resolution,
    // and moves a band left at its default, half the window's height, to half the game's.
    // The default band can only be told apart on the first apply, while texSize still holds the window's size.
    const fitted = new WeakSet();
    function fitToGame(uniforms) {
        const { texSize, start, end } = uniforms;
        const height = window.Graphics.height;
        if (!fitted.has(uniforms)) {
            fitted.add(uniforms);
            const middle = texSize.y / 2;
            if (start.x === 0 && start.y === middle && end.x === 600 && end.y === middle) start.y = end.y = height / 2;
        }
        texSize.set(window.Graphics.width, height);
    }

    // HEVC alpha survives a canvas upload, while WebKit drops it when WebGL uploads a video directly.
    const alphaURLs = new Set(), alphaCanvases = new WeakMap(), alphaPlays = new WeakMap(), videos = [];
    const playVideo = HTMLMediaElement.prototype.play;
    // The internal reload aborts an earlier play(). Its caller must await the replacement playback.
    HTMLMediaElement.prototype.play = function (...args) {
        stoppedVideos.delete(this);
        const before = alphaPlays.get(this);
        return playVideo.apply(this, args).catch(error => {
            const replacement = alphaPlays.get(this);
            if (error.name === 'AbortError' && replacement && replacement !== before) return replacement;
            throw error;
        });
    };
    // A video at its end is already paused when its `ended` event is on the way, so a game that stops it in that gap,
    // as MoviePicture does to destroy a clip, changes nothing the event could show. This records it.
    const stoppedVideos = new WeakSet();
    const pauseVideo = HTMLMediaElement.prototype.pause;
    HTMLMediaElement.prototype.pause = function (...args) {
        stoppedVideos.add(this);
        return pauseVideo.apply(this, args);
    };
    function playAfterReload(video) {
        const replacement = playVideo.call(video);
        alphaPlays.set(video, replacement);
        replacement.catch(() => {});
    }
    const earlyReady = new WeakMap();
    const createElement = document.createElement;
    document.createElement = function (...args) {
        const element = createElement.apply(this, args);
        if (element instanceof HTMLVideoElement) {
            videos.push(new WeakRef(element));
            watchFirstFrame(element);
            element.addEventListener('canplaythrough', () => {
                const ready = earlyReady.get(element);
                if (ready) ready();
            });
        }
        return element;
    };
    const pictured = new WeakSet();
    function watchFirstFrame(video) {
        if (!video.requestVideoFrameCallback) return;
        const watch = () => video.requestVideoFrameCallback(() => pictured.add(video));
        watch();
        video.addEventListener('emptied', () => {
            pictured.delete(video);
            watch();
        });
    }
    function videoURL(video) {
        if (video.currentSrc) return video.currentSrc.split('#')[0];
        if (video.src) return video.src.split('#')[0];
        const source = video.querySelector && video.querySelector('source');
        return source ? source.src.split('#')[0] : '';
    }
    function drawable(video) {
        return !alphaURLs.has(videoURL(video)) || (pictured.has(video) && !video.seeking);
    }
    window.__vndegen.alphaVideo = (url) => {
        url = url.split('#')[0];
        // The handler writes a backslash in a clip's name as %5C, while the page's elements keep what the game wrote.
        const names = new Set([url, url.replace(/%5C/g, '\\')]);
        names.forEach(name => alphaURLs.add(name));
        // WebKit keeps the WebM reader selected from the URL even when the response is QuickTime.
        // A typed source selects the HEVC reader; reloading preserves the plugin's media event listeners.
        const live = new Set(document.querySelectorAll('video'));
        for (let i = videos.length - 1; i >= 0; i--) {
            const video = videos[i].deref();
            if (video) live.add(video); else videos.splice(i, 1);
        }
        for (const video of live) {
            const direct = names.has(video.src.split('#')[0]);
            if (!direct && (video.src || video.currentSrc && !names.has(video.currentSrc.split('#')[0]))) continue;
            let source = [...video.querySelectorAll('source')].find(item => names.has(item.src.split('#')[0]));
            if (!direct && (!source || source.type === 'video/quicktime')) continue;
            const playing = !video.paused || video.autoplay;
            if (!source) {
                source = document.createElement('source');
                source.src = url;
            }
            video.prepend(source);
            source.type = 'video/quicktime';
            if (direct) video.removeAttribute('src');
            video.load();
            if (playing) playAfterReload(video);
        }
    };
    const loadMedia = HTMLMediaElement.prototype.load;
    HTMLMediaElement.prototype.load = function () {
        const direct = this.src && this.src.split('#')[0];
        if (direct && alphaURLs.has(direct)) {
            let source = [...this.querySelectorAll('source')].find(item => item.src.split('#')[0] === direct);
            if (!source) {
                source = document.createElement('source');
                source.src = direct;
            }
            this.prepend(source);
            source.type = 'video/quicktime';
            this.removeAttribute('src');
        }
        for (const source of this.querySelectorAll('source')) {
            if (alphaURLs.has(source.src.split('#')[0])) source.type = 'video/quicktime';
        }
        return loadMedia.apply(this, arguments);
    };
    const loadingVideoStyle = document.createElement('style');
    loadingVideoStyle.textContent = 'video[data-vndegen-loading] { visibility: hidden !important; }';
    document.addEventListener('loadstart', (event) => {
        if (!(event.target instanceof HTMLVideoElement)) return;
        // A looping video that restarts keeps showing its last frame.
        if (restarting.has(event.target)) return;
        if (!loadingVideoStyle.isConnected) document.documentElement.appendChild(loadingVideoStyle);
        event.target.setAttribute('data-vndegen-loading', '');
    }, true);
    document.addEventListener('loadeddata', (event) => {
        if (event.target instanceof HTMLVideoElement) event.target.removeAttribute('data-vndegen-loading');
    }, true);
    function alphaSource(video) {
        if (!alphaURLs.has(videoURL(video))) return video;
        let state = alphaCanvases.get(video);
        if (!state) {
            state = { canvas: document.createElement('canvas'), dirty: true };
            alphaCanvases.set(video, state);
            const changed = () => { state.dirty = true; video.requestVideoFrameCallback(changed); };
            video.requestVideoFrameCallback(changed);
            for (const event of ['emptied', 'pause', 'ended']) {
                video.addEventListener(event, () => { state.canvas.width = 0; state.dirty = true; });
            }
        }
        const canvas = state.canvas;
        if (canvas.width !== video.videoWidth || canvas.height !== video.videoHeight) {
            canvas.width = video.videoWidth;
            canvas.height = video.videoHeight;
            state.dirty = true;
        }
        if (state.dirty && !video.seeking) {
            const context = canvas.getContext('2d');
            context.clearRect(0, 0, canvas.width, canvas.height);
            context.drawImage(video, 0, 0);
            state.dirty = false;
        }
        return canvas;
    }
    for (const Context of [window.WebGLRenderingContext, window.WebGL2RenderingContext]) {
        if (!Context) continue;
        for (const name of ['texImage2D', 'texSubImage2D']) {
            const upload = Context.prototype[name];
            Context.prototype[name] = function (...args) {
                const last = args.length - 1;
                const video = args[last];
                if (video instanceof HTMLVideoElement) {
                    const state = watchedVideos.get(video);
                    if (state && state.mode === 'kept') {
                        args[last] = state.frames[state.shown].canvas;
                    } else if (drawable(video) && (pictured.has(video) || video.readyState >= HTMLMediaElement.HAVE_CURRENT_DATA)
                        && (!restarting.has(video) || video.readyState >= HTMLMediaElement.HAVE_CURRENT_DATA)) {
                        args[last] = alphaSource(video);
                    } else {
                        // A video reloading to loop has no picture yet, and uploading it would flash black, so its
                        // texture keeps the frame it has. PIXI counts a texture as made once it asks, so one it makes
                        // now, whether it's new, restored or evicted, is made blank for later frames to update.
                        if (name === 'texSubImage2D') return;
                        const blank = args[last] = document.createElement('canvas');
                        blank.width = video.videoWidth;
                        blank.height = video.videoHeight;
                    }
                }
                return upload.apply(this, args);
            };
        }
    }

    // A looping WebM reloads at its end instead of using WebKit's loop, as in tyrano.js. On an iPad simulator a seek in a
    // WebM with Vorbis sound never finishes, whatever its video codec, and only a reload gets the picture moving again.
    // Other WebMs seek back but show nothing new for about 500 ms at each turn, which a reload cuts to about 100 ms. A
    // game still reads and clears the property, and hears `ended` only from a video that isn't looping. Alpha clips and
    // kept frames must go on without reloading, and an MP4 seeks faster than it reloads, so at their first end they take
    // WebKit's loop.
    const loopingVideos = new WeakSet(), hookedVideos = new WeakSet(), restarting = new WeakSet();
    const nativeLoop = Object.getOwnPropertyDescriptor(HTMLMediaElement.prototype, 'loop');
    const nativeTime = Object.getOwnPropertyDescriptor(HTMLMediaElement.prototype, 'currentTime');
    const reloads = (video) => {
        const url = video.currentSrc.split('#')[0];
        return /\.webm$/i.test(url) && !alphaURLs.has(url);
    };
    function restart(video) {
        const rate = video.playbackRate;
        restarting.add(video);
        // PIXI would size the sprite to nothing while the reloading video has no size.
        for (const name of ['videoWidth', 'videoHeight']) {
            Object.defineProperty(video, name, { configurable: true, value: video[name] });
        }
        // The engine's handler plays and shows a movie once it has loaded. For a reload of one already showing, that
        // would undo a stop the game made in the meantime.
        const onLoaded = video.readyState >= HTMLMediaElement.HAVE_CURRENT_DATA ? video.onloadeddata : null;
        if (onLoaded) video.onloadeddata = null;
        video.addEventListener('loadeddata', () => {
            restarting.delete(video);
            delete video.videoWidth;
            delete video.videoHeight;
            if (onLoaded && !video.onloadeddata) video.onloadeddata = onLoaded;
        }, { once: true });
        // The game may stop the video before the `play` event below arrives. PIXI 4 would then start updating the
        // texture of a clip that has been destroyed, and the error would stop the game.
        video.addEventListener('play', (event) => {
            if (video.paused) event.stopImmediatePropagation();
        }, { capture: true, once: true });
        video.load();
        video.playbackRate = rate;
        playAfterReload(video);
    }
    // A capture listener runs first on the video itself, so the game's own listeners don't hear this end. It has to be
    // on the video because picture plugins never add theirs to the page, and the event wouldn't reach the document.
    function loopAtEnd(event) {
        const video = event.target;
        if (!loopingVideos.has(video)) return;
        event.stopImmediatePropagation();
        if (stoppedVideos.has(video)) return;
        const state = watchedVideos.get(video);
        // Keeping frames goes on over WebKit's loop only if it has begun. One that missed the first frame reloads.
        const keeps = state && state.mode !== 'native' && (state.mode !== 'keeping' || state.frames.length > 0);
        if (reloads(video) && !keeps) return restart(video);
        // A new source in this element decides again.
        video.addEventListener('emptied', () => video.removeAttribute('loop'), { once: true });
        nativeLoop.set.call(video, true);
        nativeTime.set.call(video, 0);
        playAfterReload(video);
    }
    Object.defineProperty(HTMLVideoElement.prototype, 'loop', {
        configurable: true,
        get() { return loopingVideos.has(this) || this.hasAttribute('loop'); },
        set(value) {
            // Some plugins set this on every frame, which must leave WebKit's loop running where loopAtEnd started it.
            if (value && loopingVideos.has(this)) return;
            this.removeAttribute('loop');
            if (!value) return loopingVideos.delete(this);
            loopingVideos.add(this);
            if (hookedVideos.has(this)) return;
            hookedVideos.add(this);
            this.addEventListener('ended', loopAtEnd, true);
        },
    });
    // The game's own seeks hang the same way. MoviePicture seeks to 0 as each clip starts. A seek to 0 while playing
    // reloads, and any other restarts the clip if it hasn't finished in a second, since no seek can work in such a file.
    Object.defineProperty(HTMLMediaElement.prototype, 'currentTime', {
        ...nativeTime,
        set(value) {
            const state = watchedVideos.get(this);
            const kept = state && (state.mode === 'kept' || state.mode === 'ready');
            if (this instanceof HTMLVideoElement && !this.paused && !kept && reloads(this)) {
                if (Number(value) === 0) {
                    if (state) seekTo(state, 0);
                    return restart(this);
                }
                // A game that has paused the video meanwhile, as MoviePicture does to destroy one, wants it stopped.
                setTimeout(() => { if (this.seeking && !this.paused) restart(this); }, 1000);
            }
            if (this instanceof HTMLVideoElement && alphaURLs.has(videoURL(this)) && Number(value) === 0
                && this.currentTime === 0 && !this.seeking) {
                if (state) seekTo(state, 0);
                return;
            }
            nativeTime.set.call(this, value);
            if (state) seekTo(state, Number(value));
        },
    });

    // Short looping videos, mostly animated GIFs converted to WebM for picture plugins such as PKD_VPlayer. WebKit takes
    // such a video's length as its last frame's start plus a guess, not the length the file states, so it ends the loop
    // early, then seeks back to the start and shows nothing new for about 300 ms: a 0.56 s loop of four frames took
    // 0.75 s, stuttered at each turn, and fell out of step with the sound made for it. Here the first whole pass of a
    // WebM that states its length is kept frame by frame, and from then on the texture shows those frames as the video
    // plays, over the stated length. PIXI also marked a video texture changed on every tick, so WebKit copied the same
    // frame to the GPU 60 times a second at about 4 ms a copy. Now each new frame is copied once.
    const loopLimits = { seconds: 10, bytes: (navigator.maxTouchPoints > 0 ? 32 : 128) << 20, start: 0.02, step: 250 };
    const videoStates = new WeakMap(), watchedVideos = new WeakMap();
    const fileTimelines = new Map();
    // Kept frames do not play while the session is paused, whether or not PIXI's shared ticker goes on updating them.
    let sessionPaused = false, resumedAt = 0;
    const readyClips = [];
    function smoothVideoLoops(pixi) {
        if (!pixi || !('requestVideoFrameCallback' in HTMLVideoElement.prototype)) return;
        const VideoResource = pixi.resources && pixi.resources.VideoResource;
        if (!VideoResource) {
            const VideoBaseTexture = pixi.VideoBaseTexture;
            if (!VideoBaseTexture || patched.has(VideoBaseTexture)) return;
            patched.add(VideoBaseTexture);
            if (typeof VideoBaseTexture.prototype._onCanPlay === 'function') {
                const onCanPlay = VideoBaseTexture.prototype._onCanPlay;
                VideoBaseTexture.prototype._onCanPlay = function () {
                    if (!this.source || !this.source.videoWidth || !this.source.videoHeight) return;
                    return onCanPlay.apply(this, arguments);
                };
            }
            const update = VideoBaseTexture.prototype.update;
            VideoBaseTexture.prototype.update = function () {
                if (this.hasLoaded && this.source instanceof HTMLVideoElement) {
                    const frame = videoFrame(this) + '/' + drawable(this.source) + '/' + this.realWidth + 'x' + this.realHeight;
                    if (frame === this.vndegenFrame) return;
                    this.vndegenFrame = frame;
                }
                return update.apply(this, arguments);
            };
            const destroy = VideoBaseTexture.prototype.destroy;
            VideoBaseTexture.prototype.destroy = function () {
                const state = videoStates.get(this);
                if (state) dropFrames(state, 'done');
                videoStates.delete(this);
                return destroy.apply(this, arguments);
            };
            return;
        }
        if (!pixi.BaseTexture) return;
        const installed = pixi.resources.INSTALLED, place = installed ? installed.indexOf(VideoResource) : -1;
        if (place >= 0) {
            installed[place] = function (source, options) {
                return new VideoResource(takeReadyClip(source) || source, options);
            };
            installed[place].test = VideoResource.test;
        }
        if (patched.has(VideoResource)) return;
        patched.add(VideoResource);
        if (typeof VideoResource.prototype._onCanPlay === 'function') {
            const onCanPlay = VideoResource.prototype._onCanPlay;
            VideoResource.prototype._onCanPlay = function () {
                if (!this.source || !this.source.videoWidth || !this.source.videoHeight) return;
                return onCanPlay.apply(this, arguments);
            };
        }
        if (typeof VideoResource.prototype.load === 'function') {
            const loadResource = VideoResource.prototype.load;
            VideoResource.prototype.load = function () {
                const source = this.source;
                if (source && !earlyReady.has(source)) {
                    earlyReady.set(source, () => {
                        if (!this.destroyed && !this.valid && source.videoWidth && source.videoHeight
                            && typeof this._onCanPlay === 'function') {
                            this._onCanPlay();
                        }
                    });
                }
                return loadResource.apply(this, arguments);
            };
        }
        const update = pixi.BaseTexture.prototype.update;
        pixi.BaseTexture.prototype.update = function () {
            const resource = this.resource;
            if (this.valid && resource instanceof VideoResource && resource.source) {
                // A resize must reach the texture even when the frame has not changed.
                const frame = videoFrame(resource) + '/' + drawable(resource.source) + '/' + this.realWidth + 'x' + this.realHeight;
                if (frame === this.vndegenFrame) return;
                this.vndegenFrame = frame;
            }
            return update.apply(this, arguments);
        };
        const upload = VideoResource.prototype.upload;
        VideoResource.prototype.upload = function (renderer, baseTexture, glTexture, source) {
            const state = videoStates.get(this);
            const kept = state && state.mode === 'kept' ? state.frames[state.shown].canvas : null;
            return upload.call(this, renderer, baseTexture, glTexture, source || kept);
        };
        const dispose = VideoResource.prototype.dispose;
        VideoResource.prototype.dispose = function () {
            const state = videoStates.get(this);
            if (state) dropFrames(state, 'done');
            videoStates.delete(this);
            return dispose.apply(this, arguments);
        };
    }

    // What the texture should show now: a count of the frames the video has presented, or which kept frame is due.
    function videoFrame(resource) {
        const video = resource.source;
        let state = videoStates.get(resource);
        if (!state || state.video !== video) {
            state = watchedVideos.get(video) || watchVideo(video);
            videoStates.set(resource, state);
        }
        if (state.mode !== 'kept') return state.presented;
        if (!video.loop) {
            dropFrames(state, 'native');
            return state.presented;
        }
        // The kept frames play as far as the video has played since the last update. A long gap between updates counts
        // as one short step, so the clip goes on near where it stopped.
        const now = performance.now();
        const elapsed = Math.min(now - Math.max(state.tick, resumedAt), loopLimits.step);
        state.tick = now;
        if (!video.paused && !sessionPaused) {
            const position = state.position + elapsed / 1000 * video.playbackRate;
            state.position = position % state.length;
        }
        const frames = state.frames;
        let shown = 0;
        while (shown + 1 < frames.length && frames[shown + 1].time <= state.position) shown++;
        state.shown = shown;
        return -1 - shown;
    }

    function watchVideo(video) {
        const state = { video, mode: 'keeping', presented: 0, frames: [], bytes: 0, count: -1, last: 0, position: 0 };
        const onFrame = (now, meta) => {
            if (state.mode === 'done') return;
            state.presented++;
            video.requestVideoFrameCallback(onFrame);
            if (state.mode !== 'keeping') return;
            try {
                keepFrame(state, now, meta);
            } catch (e) {
                dropFrames(state, 'native');
            }
        };
        video.requestVideoFrameCallback(onFrame);
        // A new source starts over.
        video.addEventListener('emptied', () => {
            if (state.mode === 'done') return;
            dropFrames(state, 'keeping');
            Object.assign(state, {
                count: -1, last: 0, position: 0, length: undefined, times: undefined,
            });
        });
        watchedVideos.set(video, state);
        return state;
    }

    // The game's seek moves the kept frames' position, also while their length is still being read, or starts keeping
    // over.
    function seekTo(state, time) {
        if (state.mode === 'keeping') dropFrames(state, 'keeping');
        else if (state.mode !== 'done') state.position = time;
    }

    // Keeps each frame of one whole pass, from a frame at the start up to the next return to it.
    function keepFrame(state, now, meta) {
        const video = state.video, time = meta.mediaTime;
        if (video.seeking) return;
        if (!(video.duration <= loopLimits.seconds)) return dropFrames(state, 'native');
        if (!video.loop && !video.paused) return dropFrames(state, 'native');
        if (state.length === undefined) {
            state.length = null;
            const url = video.currentSrc;
            fileTimeline(url).then((timeline) => {
                if (video.currentSrc !== url || state.mode === 'done') return;
                state.length = timeline ? timeline.length : 0;
                state.times = timeline && timeline.times;
                if (state.mode === 'ready') {
                    finishKeeping(state, performance.now());
                } else if (state.mode === 'keeping' && keptAll(state)) {
                    state.position = state.last;
                    finishKeeping(state, performance.now());
                }
            });
        }
        // A pass ends where the time goes back to the start. A clip at 60 fps has more than one frame near the start.
        const atStart = time < loopLimits.start, wrapped = atStart && time < state.last;
        state.last = time;
        // A frame skipped while keeping would be missing from every later pass.
        const skipped = state.count >= 0 && meta.presentedFrames !== state.count + 1;
        state.count = meta.presentedFrames;
        if (skipped) dropFrames(state, 'keeping');
        if (wrapped && state.frames.length) {
            state.position = time;
            return finishKeeping(state, now);
        }
        if (!atStart && !state.frames.length) return;
        const canvas = document.createElement('canvas');
        canvas.width = video.videoWidth;
        canvas.height = video.videoHeight;
        state.bytes += canvas.width * canvas.height * 4;
        if (state.bytes > loopLimits.bytes) return dropFrames(state, 'native');
        canvas.getContext('2d').drawImage(video, 0, 0);
        state.frames.push({ time, canvas });
        // With the file's frame times, the pass is whole at its last frame, before WebKit stalls at its end.
        if (keptAll(state)) {
            state.position = time;
            finishKeeping(state, now);
        }
    }

    function keptAll(state) {
        return !!state.times && state.times.every((start) => state.frames.some((frame) => Math.abs(frame.time - start) < 0.002));
    }

    // Plays the kept frames once the file's length is known, null while it is being read. A video whose length cannot
    // be read, 0, plays as WebKit plays it.
    function finishKeeping(state, now) {
        const frames = state.frames;
        if (state.length === null) {
            state.mode = 'ready';
        } else if (state.length > frames[frames.length - 1].time) {
            const position = state.position % state.length;
            Object.assign(state, { mode: 'kept', position, tick: now, shown: 0 });
        } else {
            dropFrames(state, 'native');
        }
    }

    function dropFrames(state, mode) {
        for (const frame of state.frames) frame.canvas.width = 0;
        state.frames = [];
        state.bytes = 0;
        state.mode = mode;
    }

    // The length a WebM file states in its Segment Info and when each video frame starts, or null.
    function fileTimeline(url) {
        if (!fileTimelines.has(url)) {
            fileTimelines.set(url, fetch(url, { headers: { 'X-VNDegen-Original': '1' } })
                .then((response) => response.arrayBuffer()).then(webmTimeline).catch(() => null));
        }
        return fileTimelines.get(url);
    }

    function webmTimeline(buffer) {
        const data = new DataView(buffer);
        let at = 0;
        // An EBML variable-length integer. IDs keep their length marker, sizes drop it. A size of all ones is unknown.
        const read = (isID) => {
            const first = data.getUint8(at);
            let length = 1;
            while (length <= 8 && !(first & (0x80 >> (length - 1)))) length++;
            if (length > 8) throw new RangeError('bad EBML length');
            let value = isID ? first : first & (0xff >> length), ones = value === 0xff >> length;
            for (let i = 1; i < length; i++) {
                const byte = data.getUint8(at + i);
                value = value * 256 + byte;
                ones = ones && byte === 0xff;
            }
            at += length;
            return isID || !ones ? value : Infinity;
        };
        const number = (body, size) => {
            let value = 0;
            for (let i = 0; i < size; i++) value = value * 256 + data.getUint8(body + i);
            return value;
        };
        // Calls visit with each child of the element whose body runs from body to end, and returns after them.
        const children = (body, end, visit) => {
            for (at = body; at < end;) {
                const id = read(true), size = read(false), start = at;
                if (size === Infinity || start + size > end) throw new RangeError('bad child size');
                visit(id, start, size);
                at = start + size;
            }
        };
        // A SimpleBlock or Block starts with its track, its time after the Cluster's, and flags. A laced block holds
        // more than one frame under that one time.
        const block = (body, size) => {
            at = body;
            const track = read(false);
            const laced = data.getUint8(at + 2) & 0x06;
            if ((videoTrack === null || track === videoTrack) && laced) throw new RangeError('laced');
            return { track, time: cluster + data.getInt16(at) };
        };
        // Segment, Info, Tracks, a TrackEntry and its Video, and a Cluster hold what is read here. A BlockGroup is read
        // whole. Everything else is skipped by its size.
        const containers = [0x18538067, 0x1549a966, 0x1654ae6b, 0xae, 0xe0, 0x1f43b675];
        let scale = 1e6, duration = null, entry = {}, videoTrack = null, cluster = 0, blocks = [];
        try {
            while (at < data.byteLength) {
                const id = read(true), size = read(false), body = at;
                if (size !== Infinity && body + size > data.byteLength) throw new RangeError('cut short');
                if (containers.includes(id)) {
                    if (id === 0xae) entry = {};
                    continue;
                }
                if (size === Infinity) break;
                if (id === 0x2ad7b1) {
                    scale = number(body, size);
                } else if (id === 0x4489) {
                    duration = size === 4 ? data.getFloat32(body) : size === 8 ? data.getFloat64(body) : null;
                } else if (id === 0xd7 || id === 0x83) {
                    entry[id === 0xd7 ? 'number' : 'type'] = number(body, size);
                    if (entry.type === 1 && entry.number !== undefined && videoTrack === null) {
                        videoTrack = entry.number;
                    }
                } else if (id === 0xe7) {
                    cluster = number(body, size);
                } else if (id === 0xa3) {
                    blocks.push(block(body, size));
                } else if (id === 0xa0) {
                    children(body, body + size, (child, childBody, childSize) => {
                        if (child === 0xa1) blocks.push(block(childBody, childSize));
                    });
                }
                at = body + size;
            }
        } catch (e) {
            // A frame list that may be short would end a pass early, so a file that does not read cleanly gives none.
            blocks = [];
        }
        if (!(duration > 0 && scale > 0)) return null;
        const times = [...new Set(blocks.filter((block) => videoTrack === null || block.track === videoTrack)
            .map((block) => block.time * scale / 1e9))].sort((a, b) => a - b);
        return {
            length: duration * scale / 1e9,
            times: times.length ? times : null,
        };
    }
    let pixi;
    Object.defineProperty(window, 'PIXI', {
        configurable: true,
        get: () => pixi,
        set(value) {
            if (value === pixi) return;
            pixi = value;
            if (value) smoothVideoLoops(value);
            const filter = value && value.Filter;
            if (!filter) return;
            const apply = filter.prototype.apply;
            filter.prototype.apply = function () {
                const tiltShift = pixi.filters && pixi.filters.TiltShiftAxisFilter;
                if (tiltShift && this instanceof tiltShift && window.Graphics) fitToGame(this.uniforms);
                return apply.apply(this, arguments);
            };
        },
    });

    // A canvas keeps whatever font its text was drawn in, so text drawn before a font substitute loads would stay in
    // the fallback font. The boot scene waits for the substitutes the game names (see fonts.js).
    document.addEventListener('load', () => {
        if (typeof Scene_Boot !== 'function') return;
        wrap(Scene_Boot.prototype, 'isReady', (isReady) => function () {
            return window.__vndegen.fontsReady !== false && isReady.apply(this, arguments);
        });
    }, true);

    const sourceless = new WeakMap();
    function failed(video) {
        if (video.networkState !== HTMLMediaElement.NETWORK_NO_SOURCE) {
            sourceless.delete(video);
            return false;
        }
        if (!sourceless.has(video)) sourceless.set(video, performance.now());
        return performance.now() - sourceless.get(video) > 1000;
    }
    function videoPending(video) {
        return !!video && !failed(video) && (video.readyState < HTMLMediaElement.HAVE_CURRENT_DATA || !drawable(video));
    }
    function clipsLoading(scene) {
        if (scene && scene._vwStorage && Object.values(scene._vwStorage).some((clip) => {
            if (!clip || clip.isDestroyed()) return false;
            const video = clip._textureSource(clip.vidTexture);
            return !!video && !failed(video) && (!clip.isLoaded() || videoPending(video));
        })) return true;
        if (window.Niji && window.Niji.videoMap && Object.values(window.Niji.videoMap).some((clip) => {
            if (!clip || clip._destroyed || clip.destroyed) return false;
            const video = clip._source || (clip._texture && clip._texture.baseTexture
                && clip._texture.baseTexture.resource && clip._texture.baseTexture.resource.source);
            if (!clip._loaded) return !video || !failed(video);
            return videoPending(video);
        })) return true;
        const pictures = scene && scene._spriteset && scene._spriteset._pictureContainer
            && scene._spriteset._pictureContainer.children;
        if (pictures && pictures.some((sprite) => {
            const bitmap = sprite && sprite.bitmap;
            if (!bitmap || !bitmap._video) return false;
            return !failed(bitmap._video) && (!bitmap.isReady() || videoPending(bitmap._video));
        })) return true;
        return false;
    }
    function holdStill(parent, child, video, configure) {
        const scene = window.SceneManager && window.SceneManager._scene;
        if (!scene || !parent || !video || !video.videoWidth || !video.videoHeight || !drawable(video) || !pixi) return;
        const state = watchedVideos.get(video);
        const picture = state && state.mode === 'kept' ? state.frames[state.shown].canvas : alphaSource(video);
        const canvas = document.createElement('canvas');
        canvas.width = video.videoWidth;
        canvas.height = video.videoHeight;
        canvas.getContext('2d').drawImage(picture, 0, 0);
        const still = new pixi.Sprite(new pixi.Texture(new pixi.BaseTexture(canvas)));
        configure(still);
        for (const method of ['render', 'renderWebGL', 'renderCanvas']) {
            const draw = still[method];
            if (typeof draw !== 'function') continue;
            still[method] = function () {
                if (clipsLoading(scene)) return draw.apply(this, arguments);
                this.renderable = false;
                setTimeout(() => {
                    if (!this._destroyed && !this.destroyed) {
                        this.destroy({ texture: true, baseTexture: true });
                    }
                }, 0);
            };
        }
        const at = parent.getChildIndex(child);
        if (at >= 0) parent.addChildAt(still, at);
    }
    function copySpriteTransform(still, sprite) {
        if (still.position.copyFrom) still.position.copyFrom(sprite.position);
        else still.position.set(sprite.x, sprite.y);
        if (still.scale.copyFrom) still.scale.copyFrom(sprite.scale);
        else still.scale.set(sprite.scale.x, sprite.scale.y);
        if (still.pivot.copyFrom) still.pivot.copyFrom(sprite.pivot);
        else still.pivot.set(sprite.pivot.x, sprite.pivot.y);
        if (still.anchor.copyFrom) still.anchor.copyFrom(sprite.anchor);
        else still.anchor.set(sprite.anchor.x, sprite.anchor.y);
        still.rotation = sprite.rotation;
        still.alpha = sprite.alpha;
        if (sprite.blendMode !== undefined) still.blendMode = sprite.blendMode;
    }
    function leaveStill(clip) {
        const scene = window.SceneManager && window.SceneManager._scene, surface = clip.surface;
        const video = clip._textureSource(clip.vidTexture);
        if (!scene || !scene._vwStorage || !clip.isLoaded()) return;
        holdStill(clip.parent, clip, video, (still) => {
            clip.transform.updateLocalTransform();
            surface.transform.updateLocalTransform();
            still.anchor.copyFrom(surface.anchor);
            still.transform.setFromMatrix(clip.transform.localTransform.clone().append(surface.transform.localTransform));
            still.alpha = clip.alpha * surface.alpha;
        });
    }
    function leaveSpriteStill(sprite, video) {
        if (!sprite || !sprite.parent || !sprite.visible || !video) return;
        holdStill(sprite.parent, sprite, video, (still) => copySpriteTransform(still, sprite));
    }
    document.addEventListener('load', () => {
        if (pixi) smoothVideoLoops(pixi);
        if (typeof VWSprite === 'function' && pixi && pixi.Sprite.prototype.render) {
            wrap(VWSprite.prototype, '_selfStop', (stop) => function () {
                try {
                    leaveStill(this);
                } catch (e) {
                    console.warn('clip still: ' + e.message);
                }
                return stop.apply(this, arguments);
            });
        }
        if (typeof Spriteset_Base === 'function' && pixi) {
            wrap(Spriteset_Base.prototype, 'removeVideo', (removeVideo) => function (sprite) {
                try {
                    const video = sprite && (sprite._source || (sprite._texture && sprite._texture.baseTexture
                        && sprite._texture.baseTexture.resource && sprite._texture.baseTexture.resource.source));
                    if (video instanceof HTMLVideoElement) leaveSpriteStill(sprite, video);
                } catch (e) {
                    console.warn('clip still: ' + e.message);
                }
                return removeVideo.apply(this, arguments);
            });
        }
        if (typeof Sprite_Picture === 'function' && pixi) {
            for (const method of ['loadVideo', 'destroyVideo', 'clearVideo']) {
                wrap(Sprite_Picture.prototype, method, (clear) => function () {
                    try {
                        const bitmap = this.bitmap;
                        const video = bitmap && bitmap._video;
                        if (video instanceof HTMLVideoElement && !bitmap._vndegenStill) {
                            bitmap._vndegenStill = true;
                            leaveSpriteStill(this, video);
                        }
                    } catch (e) {
                        console.warn('clip still: ' + e.message);
                    }
                    return clear.apply(this, arguments);
                });
            }
        }
        if (typeof Scene_Map === 'function') {
            wrap(Scene_Map.prototype, 'isReady', (isReady) => function () {
                return isReady.apply(this, arguments) && !preparing();
            });
        }
        if (typeof DataManager === 'undefined' || !pixi || !pixi.resources || !pixi.resources.INSTALLED) return;
        wrap(DataManager, 'onLoad', (onLoad) => function (object) {
            if (object && object.data && Array.isArray(object.events)) prepareClips(object.events);
            return onLoad.apply(this, arguments);
        });
    }, true);
    function prepareClips(events) {
        const wanted = [], warm = new Set();
        const encrypted = window.$plugins && window.$plugins.some((plugin) => plugin.status && plugin.name === 'Club_VideoDecrypt');
        for (const event of events) {
            for (const page of (event && event.pages) || []) {
                for (const { code, parameters } of page.list) {
                    if (code !== 357 || !parameters || !parameters[3]) continue;
                    if (parameters[0] === 'PKD_VPlayer' && parameters[1] === 'ShowVAnim' && parameters[3].id) {
                        const url = 'movies/' + parameters[3].id + '.webm';
                        if (wanted.length < 8 && wanted.filter((other) => other === url).length < 2) wanted.push(url);
                    } else if (!encrypted && parameters[0] === 'NIJI_VideoPlayer' && parameters[1] === 'load'
                        && parameters[3].filename && warm.size < 8) {
                        const name = String(parameters[3].filename);
                        warm.add('movies/' + (/\.\w+$/.test(name) ? name : name + '.webm'));
                    }
                }
            }
        }
        for (const clip of readyClips.splice(0)) {
            const at = wanted.indexOf(clip.url);
            if (at >= 0) {
                wanted.splice(at, 1);
                readyClips.push(clip);
            } else {
                clip.dropped = true;
                if (clip.video) unload(clip.video);
            }
        }
        for (const url of wanted) prepareClip(url, performance.now() + 5000);
        for (const url of warm) fetch(url, { method: 'HEAD' }).catch(() => {});
    }
    function prepareClip(url, deadline) {
        const clip = { url, deadline, video: null, dropped: false };
        readyClips.push(clip);
        fetch(url, { method: 'HEAD' }).then((response) => {
            if (clip.dropped) return;
            if (!response.ok) throw new Error('missing');
            const video = clip.video = document.createElement('video'), source = document.createElement('source');
            for (const name of ['webkit-playsinline', 'playsinline']) video.setAttribute(name, '');
            video.setAttribute('preload', 'auto');
            source.src = url;
            source.type = 'video/webm';
            video.appendChild(source);
            watchVideo(video);
            video.load();
        }).catch(() => { clip.deadline = 0; });
    }
    function unload(video) {
        video.replaceChildren();
        video.load();
    }
    const loaded = (clip) => !!clip.video && clip.video.readyState >= HTMLMediaElement.HAVE_FUTURE_DATA;
    function preparing() {
        return readyClips.some((clip) => !loaded(clip) && performance.now() < clip.deadline);
    }
    function takeReadyClip(url) {
        const at = readyClips.findIndex((clip) => clip.url === url && loaded(clip));
        if (at < 0) return null;
        const [clip] = readyClips.splice(at, 1);
        prepareClip(url, 0);
        return clip.video;
    }

    // iOS can end WebKit's GPU process, such as when it needs the memory, and the page loses its WebGL context. WebKit
    // restores it at once and PIXI uploads its textures again, but two parts of MZ kept what lived in the lost context.
    // Tile layers copy their tilesets into the tilemap renderer's own textures only when the tileset changes, so the
    // map went black. Effekseer, which draws battle animations, went on drawing with its lost buffers and programs, and
    // its failing calls broke PIXI's next buffer uploads, so sprites drew in the wrong places and order, more of them
    // with each battle, until the map showed none. After a restore, each tile layer copies its tilesets again, and
    // Effekseer gets a new context whose effects load again. Animations that were playing end, as their effect is gone.
    let contextGeneration = 0;
    window.addEventListener('webglcontextrestored', (event) => {
        const graphics = window.Graphics;
        if (graphics && graphics._renderer && event.target === graphics._renderer.view) {
            renewFilters(graphics._renderer);
            return;
        }
        if (!graphics || !graphics._app || event.target !== graphics._app.view) return;
        contextGeneration++;
        console.warn('WebGL context restored, restoring the tilemap and Effekseer');
        if (typeof graphics._createEffekseerContext !== 'function' || !window.effekseer) return;
        retireEffekseer(graphics);
        // MZ drops the whole PIXI application when Effekseer fails to start. Here the game keeps drawing, without
        // battle animations until the next restore.
        const app = graphics._app;
        try {
            graphics._createEffekseerContext();
        } finally {
            if (graphics._app !== app) {
                graphics._app = app;
                graphics._effekseer = null;
            }
        }
    }, true);

    // MV's PIXI 4 keeps much of what lived in the lost context after a restore: its filter manager's quad, shaders and
    // pooled render targets, each filter's shader, and the render targets, graphics and meshes it keys by CONTEXT_UID.
    // MV draws the map and windows through filters, so the map went black and the windows drew upside down. This runs
    // before PIXI's own handler on the canvas. A new CONTEXT_UID, set after PIXI has cleared its texture records under
    // the old one, makes PIXI build all of these again as it needs them. The filter manager is made only once, so its
    // own objects are replaced here, and the graphics renderer's pool of used buffers is emptied. pixi-tilemap makes its index buffer only when its indices grow, so it would go on
    // drawing the map with the lost one. Emptying them makes it build the buffer again when PIXI announces the context.
    function renewFilters(renderer) {
        const filters = renderer.filterManager, initContext = renderer._initContext;
        if (!filters || !filters.quad || typeof initContext !== 'function') return;
        console.warn('WebGL context restored, renewing PIXI 4 filters');
        renderer._initContext = function () {
            this._initContext = initContext;
            // PIXI numbers its renderers from 0, so this does not meet another renderer's number.
            this.CONTEXT_UID += 1000;
            filters.quad = new filters.quad.constructor(this.gl, this.state.attribState);
            filters.shaderCache = {};
            filters.pool = {};
            // Older versions of the plugin register as tile.
            const graphics = this.plugins && this.plugins.graphics;
            if (graphics && graphics.graphicsDataPool) graphics.graphicsDataPool.length = 0;
            const tilemap = this.plugins && (this.plugins.tilemap || this.plugins.tile);
            if (tilemap && tilemap.indexBuffer) {
                tilemap.indices = new Uint16Array(0);
                tilemap.indexBuffer = null;
            }
            return initContext.apply(this, arguments);
        };
    }

    // Frees the lost Effekseer context and every effect it made, including ones a plugin loaded itself and ones still
    // waiting for a file or texture. Their callbacks do nothing from now on, so nothing that arrives later reaches the
    // released context or reports an error for it. Deleting GL objects that went with the lost context only sets error
    // flags, which are cleared so nothing reads them as a later call's.
    function retireEffekseer(graphics) {
        const lost = graphics._effekseer, gl = graphics._app.renderer.gl;
        const effects = new Set(lost && lost.vndegenEffects);
        if (window.EffectManager) {
            for (const effect of Object.values(EffectManager._cache)) if (effect) effects.add(effect);
            EffectManager._cache = {};
        }
        if (lost) lost.vndegenRetired = true;
        for (const effect of effects) {
            effect._load = effect._update = effect._reload = () => {};
            effect.onload = effect.onerror = null;
        }
        if (!lost) return;
        for (const effect of effects) {
            if (effect.context !== lost || !effect.nativeptr) continue;
            // releaseEffect only warns about an effect still waiting for its textures, which holds native memory too.
            effect.isLoaded = true;
            try { lost.releaseEffect(effect); } catch (e) { /* already gone */ }
        }
        try { effekseer.releaseContext(lost); } catch (e) { /* already gone */ }
        for (let i = 0; i < 16 && gl.getError() !== gl.NO_ERROR; i++);
    }

    // Each Effekseer context keeps the effects it loads, for retireEffekseer. Their load and error callbacks are
    // wrapped as they are passed in, as Effekseer hands them on to its loaders by value.
    function trackEffects(context) {
        const effects = context.vndegenEffects = new Set();
        const loadEffect = context.loadEffect, releaseEffect = context.releaseEffect;
        if (typeof loadEffect !== 'function' || typeof releaseEffect !== 'function') return;
        context.loadEffect = function (...args) {
            const live = args.map((arg) => typeof arg !== 'function' ? arg
                : function () { if (!context.vndegenRetired) return arg.apply(this, arguments); });
            const effect = loadEffect.apply(this, live);
            if (effect) effects.add(effect);
            return effect;
        };
        context.releaseEffect = function (effect) {
            effects.delete(effect);
            return releaseEffect.apply(this, arguments);
        };
    }

    document.addEventListener('load', () => {
        const layer = window.Tilemap && Tilemap.Layer && Tilemap.Layer.prototype;
        if (layer) {
            wrap(layer, 'render', (render) => function () {
                if (this.vndegenContext !== contextGeneration) {
                    if (this.vndegenContext !== undefined) this._needsTexturesUpdate = true;
                    this.vndegenContext = contextGeneration;
                }
                return render.apply(this, arguments);
            });
        }
        if (window.effekseer) {
            wrap(effekseer, 'createContext', (createContext) => function () {
                const context = createContext.apply(this, arguments);
                if (context) trackEffects(context);
                return context;
            });
        }
        // MV's animations are sprites, which PIXI restores.
        const animation = window.Graphics && Graphics._createEffekseerContext && typeof Sprite_Animation === 'function'
            && Sprite_Animation.prototype;
        if (!animation) return;
        // Every method that reads an animation's handle first drops a handle, or an effect not yet playing, that
        // belongs to an Effekseer context other than the current one.
        for (const name of ['update', '_render', 'destroy', 'setRotation', 'updateEffectGeometry', 'checkEnd']) {
            wrap(animation, name, (method) => function () {
                forgetLostEffect(this);
                return method.apply(this, arguments);
            });
        }
    }, true);
    function forgetLostEffect(animation) {
        const current = window.Graphics && Graphics._effekseer;
        const handle = animation._handle;
        if (handle && handle.context && handle.context !== current) animation._handle = null;
        const effect = animation._effect;
        if (!animation._started && effect && effect.context && effect.context !== current && animation._animation
            && window.EffectManager) {
            animation._effect = EffectManager.load(animation._animation.effectName);
        }
    }

    // Early MV cores (1.2.0 in the library) build the save folder from the page's address: index.html's folder, less a
    // last /www, plus save/. On the PC that is the game's top-level save/. Here the address is vndegen://game/index.html,
    // so the folder came out as /save/, outside the game folder, and every save failed. The same rule applied to
    // index.html's path in the game folder gives the PC's folder. GameFolder.saveDirectory follows it too. The method is
    // checked after every script loads, since a plugin may replace it.
    document.addEventListener('load', () => {
        const storage = window.StorageManager;
        if (!storage || typeof storage.localFileDirectoryPath !== 'function'
            || !String(storage.localFileDirectoryPath).includes('location.pathname')) return;
        storage.localFileDirectoryPath = function () {
            return window.process.mainModule.filename.replace(/(\/www|)\/[^\/]*$/, '/save/');
        };
    }, true);

    // A paused session stops the engine's scene loop. On resume, Input.clear drops keys that were down when it paused.
    window.__vndegen.onPause = (paused) => {
        sessionPaused = paused;
        if (!paused) resumedAt = performance.now();
        const scenes = window.SceneManager;
        if (paused) {
            if (scenes && scenes.stop) scenes.stop();
        } else {
            if (window.Input && window.Input.clear) window.Input.clear();
            if (scenes && scenes.resume) scenes.resume();
        }
    };
})();
