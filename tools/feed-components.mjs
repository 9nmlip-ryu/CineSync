// Signing is deliberately separate so tests can exercise the same archives
// with a disposable key. Both channels share one runtime archive.
import {createHash} from "node:crypto";
import {execFileSync} from "node:child_process";
import {lstatSync, readdirSync, readFileSync} from "node:fs";
import {join, sep} from "node:path";
import {fileURLToPath} from "node:url";

const hash = data => createHash("sha256").update(data).digest("hex");

function scan(root) {
    const groups = {app:{}, runtime:{}};
    for (const file of readdirSync(root, {recursive:true})) {
        const path = join(root,file), stat = lstatSync(path), rel = file.split(sep).join("/");
        if (stat.isDirectory()) continue;
        // Keep the signed seed available for a first install or a reinstall.
        // Startup never overwrites a user's selected provider with this seed.
        if(rel==="app/addons/library.csaddon"&&stat.isFile()){
            execFileSync(process.execPath,[fileURLToPath(new URL("./check-bundle.mjs",import.meta.url)),path]);
            groups.runtime[rel]=hash(readFileSync(path));
            continue;
        }
        if(rel.startsWith("app/addons/")||rel.startsWith("app/worker/"))throw Error("Unexpected file "+rel);
        if (!stat.isFile() || !/^(CineSync\.exe$|app\/|docs\/|extension\/)/.test(rel) ||
            /^(app\/addon\/)|(?:^|\/)(?:provider\.dll|Bridge\.exe|PersonalRuntime\.exe|private-build\.json|runtime-approval\.json)$/i.test(rel) ||
            /\.(ini|pem|pfx|key|dpapi|csaddon|csmodule|sys|sqlite|db|log|py|pyd|torrent|dmp|pdb)$/i.test(rel)) throw Error("Unexpected file "+rel);
        // The inventory contains the channel-specific executable hash.
        const app = rel==="docs/install-tree.txt" || rel.startsWith("extension/") || rel==="docs/README.md" || rel==="docs/SUBTITLES.md" || rel==="app/imageformats/qwebp.dll" ||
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
    function archive(name,files) {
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
             input:JSON.stringify(paths.map(dest=>({dest,src:dest})))});
        const zip = readFileSync(path);
        console.log(url,paths.length,"files",zip.length,"bytes");
        return {files,digest,url,size:zip.length,sha256:hash(zip)};
    }
    return {
        app:archive("app",groups.app),
        runtime:archive("runtime",groups.runtime)
    };
}

export function branchComponents(components,version) {
    return Object.fromEntries(Object.entries(components).map(([name,record])=>
        [name,{...record,url:"v"+version+"/"+record.url}]));
}
