#!/usr/bin/env node
import { execFileSync } from "node:child_process";
import { existsSync, readFileSync, statSync } from "node:fs";
import { basename, dirname, extname, join, normalize } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const { maxKb, ignore = [], external = [], entries = [] } = JSON.parse(readFileSync(join(root, "scripts/stale-check.json"), "utf8"));
const TEXT = new Set([".ts", ".tsx", ".mts", ".js", ".mjs", ".cjs", ".jsx", ".json", ".jsonc", ".css", ".html", ".astro", ".mdx", ".py", ".sh", ".sql", ".toml", ".yml", ".yaml", ".svg", ".cpp", ".hpp", ".h", ".c", ".rsf", ".service", ".example", ""]);
const PNPM_OWN = new Set(["add", "audit", "deploy", "dlx", "exec", "install", "outdated", "remove", "run", "update", "why"]);
const EXPORT = /^export (?:abstract )?(?:async )?(?:const|let|function\*?|class|type|interface|enum) (\w+)/gm;
const NAME = /[A-Za-z_$][\w$]*/g;
const submodules = existsSync(join(root, ".gitmodules")) ? [...readFileSync(join(root, ".gitmodules"), "utf8").matchAll(/^\s*path = (.+)$/gm)].map(([, path]) => path.trim()) : [];
const missing = (path) => !existsSync(join(root, path)) && ![".cpp", ".hpp", ".h", ".ts"].some((end) => existsSync(join(root, path + end))) && !submodules.some((folder) => path.startsWith(`${folder}/`) && !existsSync(join(root, folder, ".git")));
const looksLikeCode = (word) => /[a-z][A-Z]|[A-Za-z]_[A-Za-z]/.test(word);
const read = (path) => readFileSync(join(root, path), "utf8");

export function staleErrors() {
  const files = execFileSync("git", ["ls-files", "-co", "--exclude-standard"], { cwd: root, encoding: "utf8", maxBuffer: 1 << 28 })
    .split("\n")
    .filter((path) => path && existsSync(join(root, path)) && statSync(join(root, path)).isFile());
  const ignored = (path) => ignore.some((start) => path.startsWith(start));
  const docs = files.filter((path) => path.endsWith(".md") && !ignored(path));
  const known = new Set(external.flatMap((name) => name.match(NAME) ?? []));
  const allowed = new Set(external);
  const folders = new Set(files.map((path) => path.split("/")[0]));
  const scripts = new Set();
  const uses = new Map();
  const exported = [];
  for (const path of files) {
    for (const word of path.match(NAME) ?? []) known.add(word);
    if (basename(path) === "package.json") for (const name of Object.keys(JSON.parse(read(path)).scripts ?? {})) scripts.add(name);
    if (path.endsWith(".md") || path === "scripts/stale-check.json" || !TEXT.has(extname(path)) || statSync(join(root, path)).size > 3e6) continue;
    const text = read(path);
    for (const word of text.match(NAME) ?? []) uses.set(word, (uses.get(word) ?? 0) + 1);
    if (/\.(?:ts|tsx|mjs)$/.test(path) && !entries.some((start) => path.startsWith(start)) && !/\.d\.ts$|config\.\w+$/.test(path))
      for (const [, name] of text.matchAll(EXPORT)) exported.push([path, name]);
  }

  for (const word of uses.keys()) known.add(word);

  const errors = exported.filter(([, name]) => uses.get(name) === 1 && !allowed.has(name)).map(([path, name]) => `${path}: nothing uses ${name}. Delete it, or list it in "external" in scripts/stale-check.json if another repo needs it.`);
  const reached = new Set(docs.filter((path) => /^(?:AGENTS|CLAUDE|README)\.md$/.test(path) || /\/(?:AGENTS|CLAUDE)\.md$/.test(path) || path.startsWith(".github/")));
  for (const path of reached) {
    for (const [, target] of read(path).matchAll(/([\w@./-]+\.md)\b/g))
      for (const hit of [normalize(join(dirname(path), target)), normalize(target)]) if (docs.includes(hit)) reached.add(hit);
  }

  for (const path of docs) {
    if (!reached.has(path)) errors.push(`${path}: nothing links to it from AGENTS.md or README.md. Link it where it's needed, or delete it.`);
    const text = read(path);
    for (const [, target] of text.matchAll(/\]\(([^)#\s]+)[^)]*\)/g)) {
      if (/^(?:[a-z]+:|\/)/.test(target) || allowed.has(target)) continue;
      if (!existsSync(join(root, dirname(path), decodeURI(target)))) errors.push(`${path}: links to ${target}, which doesn't exist.`);
    }
    for (const [, script] of text.matchAll(/(?:^|[`\s])pnpm (?:--filter \S+ )?(?:run )?([a-z][\w:-]*)/gm))
      if (/`|^\s/.test(text) && !PNPM_OWN.has(script) && !scripts.has(script) && !allowed.has(`pnpm ${script}`) && text.includes(`\`pnpm ${script}`)) errors.push(`${path}: pnpm ${script} isn't a script in any package.json.`);
    for (const [block] of text.matchAll(/^```[\s\S]*?^```/gm))
      for (const [, place] of block.matchAll(/^((?:[\w.-]+\/)+[\w.-]*)(?=\s|$)/gm)) if (folders.has(place.split("/")[0]) && missing(place)) errors.push(`${path}: ${place} doesn't exist.`);
    for (const [, span] of text.replace(/^```[\s\S]*?^```/gm, "").matchAll(/`([^`\n]+)`/g)) {
      if (allowed.has(span) || files.includes(span)) continue;
      const beside = /(?:^|\s)(\.\.\/([\w-]+)\/[\w@./ -]+)$/.exec(span);
      if (beside) {
        if (existsSync(join(root, "..", beside[2])) && !existsSync(join(root, beside[1]))) errors.push(`${path}: \`${span}\` names a file that doesn't exist.`);
        continue;
      }
      const file = span.split(/[\s(]/).find((part) => folders.has(part.split("/")[0]) && part.includes("/"))?.replace(/[),.;:]+$/, "").replace(/:\d+$/, "");
      if (file && !/[<>*{}$|[\]]|\.\.\./.test(file)) {
        if (missing(file) && !allowed.has(file)) errors.push(`${path}: \`${span}\` names a file that doesn't exist.`);
        continue;
      }
      if (/^https?:|^@|^0x|[<>]/.test(span)) continue;
      if (/^[\w@.-]+(?:\/[\w@.-]+)+\.(?:tsx?|mjs|css|cpp|hpp|py|json)$/.test(span) && !files.some((one) => one.endsWith(`/${span}`))) {
        errors.push(`${path}: \`${span}\` names a file that doesn't exist.`);
        continue;
      }
      const gone = (span.match(NAME) ?? []).find((word) => looksLikeCode(word) && !known.has(word));
      if (gone) errors.push(`${path}: \`${span}\` isn't in the code (${gone}). Fix or delete the line; a vendor's own name goes in "external" in scripts/stale-check.json.`);
    }
  }
  const kb = Math.ceil(docs.reduce((sum, path) => sum + statSync(join(root, path)).size, 0) / 1024);
  if (kb > maxKb) errors.push(`Docs add up to ${kb} KB, over the ${maxKb} KB in scripts/stale-check.json. Delete what the code already shows.`);
  return [...new Set(errors)];
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const errors = staleErrors();
  for (const error of errors) console.error(`- ${error}`);
  process.exit(errors.length ? 1 : 0);
}
