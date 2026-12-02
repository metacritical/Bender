
// AI-authored measurement driver appended to the vendored kernel.
async function main() {
    const warm = pisum();
    if (warm !== 1.6448340718480652) throw Error("incorrect warm result");
    if (process.env.PI_PROFILE) {
        const { Session } = require("node:inspector/promises");
        const session = new Session();
        session.connect();
        await session.post("Profiler.enable");
        console.log("ready");
        await session.post("Profiler.start");
        for (let i = 0; i < 500; i++) {
            if (pisum() !== warm) throw Error("incorrect profile result");
        }
        const { profile } = await session.post("Profiler.stop");
        require("node:fs").writeFileSync(process.env.PI_OUTPUT + ".cpuprofile", JSON.stringify(profile));
        session.disconnect();
        console.log("profile-ok");
    } else {
        for (let i = 0; i < 7; i++) {
            const start = performance.now();
            const result = pisum();
            const ms = performance.now() - start;
            console.log("pi", result.toPrecision(17), ms.toFixed(9));
        }
    }
}
main().catch(err => { console.error(err); process.exitCode = 1; });
