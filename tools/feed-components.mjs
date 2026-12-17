// Signing is deliberately separate so tests can exercise the same archives
// with a disposable key, including the two aliases required by older clients.
import {createHash} from "node:crypto";
import {execFileSync} from "node:child_process";
import {lstatSync, readdirSync, readFileSync} from "node:fs";
import {join, sep} from "node:path";

const hash = data => createHash("sha256").update(data).digest("hex");
const aliases = {"CineSyncNative.exe":"CineSync.exe", "Qt6Core.dll":"app/Qt6Core.dll"};

function scan(root) {
    const groups = {app:{}, runtime:{}};
    for (const file of readdirSync(root, {recursive:true})) {
        const path = join(root,file), stat = lstatSync(path), rel = file.split(sep).join("/");
        if (stat.isDirectory()) continue;
        if (!stat.isFile() || !/^(CineSync\.exe$|app\/|docs\/|extension\/)/.test(rel) ||
            /^(app\/addon\/)|(?:^|\/)(?:provider\.dll|Bridge\.exe|PersonalRuntime\.exe|private-build\.json|runtime-approval\.json)$/i.test(rel) ||
            /\.(ini|pem|pfx|key|dpapi|csaddon|csmodule|sys|sqlite|db|log|py|pyd|torrent|dmp|pdb)$/i.test(rel)) throw Error("Unexpected file "+rel);
        const app = rel.startsWith("extension/") || rel==="docs/README.md" || rel==="docs/SUBTITLES.md" || rel==="app/imageformats/qwebp.dll" ||
            (/\.exe$/i.test(rel) && rel!=="app/ffmpeg.exe");
        groups[app?"app":"runtime"][rel] = hash(readFileSync(path));
    }
    if (!groups.app["CineSync.exe"] || !groups.app["app/CineSync.exe"] || !groups.runtime["app/Qt6Core.dll"])
        throw Error("Incomplete deployment");
    return groups;
}

export function componentsFor(source, output, version, previous) {
    const groups = scan(source);
    if (previous && previous.app.files["app/CineSync.exe"]===groups.app["app/CineSync.exe"])
        throw Error("Beta executable must differ from the stable build");
    function archive(name,files,mapping={}) {
        const paths = Object.keys(files).sort();
        const digest = hash(paths.map(p=>p+"\t"+files[p]).join("\n"));
        if (previous?.[name]?.digest===digest) return previous[name];
        if (previous && name==="runtime") throw Error("Stable and beta runtimes must match");
        const url = "CineSync-v"+version+"-"+(previous?"beta-":"")+name+".zip";
        const path = join(output,url);
        execFileSync("pwsh.exe",["-NoProfile","-NonInteractive","-Command",
            "$ErrorActionPreference='Stop';$a=[IO.Compression.ZipFile]::Open($env:CINE_ZIP,'Create');"+
            "try{foreach($p in (ConvertFrom-Json ([Console]::In.ReadToEnd()))){"+
            "$null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($a,(Join-Path $env:CINE_DIR $p.src),$p.dest,'Optimal')}}finally{$a.Dispose()}"],
            {env:{...process.env,CINE_DIR:source,CINE_ZIP:path},windowsHide:true,
             input:JSON.stringify(paths.map(dest=>({dest,src:mapping[dest]||dest})))});
        const zip = readFileSync(path);
        console.log(url,paths.length,"files",zip.length,"bytes");
        return {files,digest,url,size:zip.length,sha256:hash(zip)};
    }
    return {
        app:archive("app",groups.app),
        runtime:archive("runtime",groups.runtime),
        launcher:archive("launcher",{"CineSyncNative.exe":groups.app["CineSync.exe"],
            "Qt6Core.dll":groups.runtime["app/Qt6Core.dll"]},aliases)
    };
}
