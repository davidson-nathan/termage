use std::{fs, path::Path, process::Command};

pub fn valid(s: &str) -> bool {
    let (base, build) = s.split_once('+').map_or((s, None), |(a, b)| (a, Some(b)));
    let (core, pre) = base
        .split_once('-')
        .map_or((base, None), |(a, b)| (a, Some(b)));
    let numeric = |v: &str| {
        !v.is_empty()
            && v.bytes().all(|c| c.is_ascii_digit())
            && (v.len() == 1 || !v.starts_with('0'))
    };
    let ids = |v: &str, prerelease: bool| {
        v.split('.').all(|p| {
            !p.is_empty()
                && p.bytes().all(|c| c.is_ascii_alphanumeric() || c == b'-')
                && (!prerelease || !p.bytes().all(|c| c.is_ascii_digit()) || numeric(p))
        })
    };
    let parts: Vec<_> = core.split('.').collect();
    parts.len() == 3
        && parts.iter().all(|p| numeric(p))
        && pre.map_or(true, |p| ids(p, true))
        && build.map_or(true, |p| ids(p, false))
}

pub fn resolve(root: &Path) -> String {
    let git = |args: &[&str]| -> String {
        Command::new("git")
            .arg("-C")
            .arg(root)
            .args(args)
            .output()
            .ok()
            .filter(|o| o.status.success())
            .map(|o| String::from_utf8_lossy(&o.stdout).trim().to_owned())
            .unwrap_or_default()
    };
    if let Ok(v) = std::env::var("TERMAGE_RELEASE_VERSION") {
        if !v.is_empty() {
            assert!(valid(&v), "invalid TERMAGE_RELEASE_VERSION");
            return v;
        }
    }
    let top = git(&["rev-parse", "--show-toplevel"]);
    let commit = if !top.is_empty()
        && Path::new(&top).canonicalize().ok().as_ref() == Some(&root.to_path_buf())
    {
        git(&["rev-parse", "--short=12", "HEAD"])
    } else {
        String::new()
    };
    if !commit.is_empty() {
        let mut best: Option<(u64, String)> = None;
        for tag in git(&["tag", "--merged", "HEAD"]).lines() {
            let Some(v) = tag.strip_prefix('v') else {
                continue;
            };
            if !valid(v) {
                continue;
            }
            if let Ok(n) = git(&["rev-list", "--count", &format!("{tag}..HEAD")]).parse::<u64>() {
                if best.as_ref().map_or(true, |(d, _)| n <= *d) {
                    best = Some((n, v.to_owned()));
                }
            }
        }
        return match best {
            Some((0, v)) => v,
            Some((n, v)) => format!("{v}-dev.{n}+g{commit}"),
            None => format!(
                "0.0.0-dev.{}+g{commit}",
                git(&["rev-list", "--count", "HEAD"])
            ),
        };
    }
    let stamp = fs::read_to_string(root.join(".termage-version")).unwrap_or_default();
    let v = stamp.trim();
    if valid(v) {
        v.to_owned()
    } else {
        "0.0.0-dev".to_owned()
    }
}
