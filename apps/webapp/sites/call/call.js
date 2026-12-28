// call.peterix.cz's part of globalThis.webapp (host-main.js), in the page's own world.
(() => {
    if (!globalThis.webapp || globalThis.webapp.callSite)
        return;

    Object.assign(globalThis.webapp, {
        callSite: true,

        // Report active calls/ringing as playing foreground video so the shell keeps the
        // screen awake and pauses any background music.
        media() {
            const st = globalThis.callApp ? globalThis.callApp.state() : "idle";
            const active = st === "calling" || st === "ringing" || st === "incall";
            return {
                playing: active,
                kind: active ? "video" : "",
                coverOnly: false,
                mark: active ? st : "",
            };
        },

        play() {
            return false;
        },

        // Back leaves to the TV shell when idle; during a call or ringing it goes to the page
        // as Escape to hang up or decline.
        back() {
            const st = globalThis.callApp ? globalThis.callApp.state() : "idle";
            return (st === "idle" || st === "setup") ? "leave" : "page";
        },
    });
})();
