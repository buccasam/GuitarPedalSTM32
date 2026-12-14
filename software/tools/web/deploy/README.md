# Hosting the web app

The web app as a website, so people can use it with nothing installed: open the address in Chrome or Edge, log in,
plug in the pedal. Each browser gets its own workspace (chains, envelopes, presets, samples, builds), so people
don't change each other's work. See `serve.py --hosted` for what differs from running it on your own PC.

What runs where:

| | |
|---|---|
| Talking to the pedal (Web Serial), the Play tab, presets | the browser |
| Saving chains, building firmware, rendering audio | the server, in the user's workspace |
| Flashing | the browser, over the same serial port: the firmware resets into ST's bootloader (`bootloader` command), `js/stm32boot.js` writes it. With no pedal connected, it downloads `pedal-<chain>.hex` for STM32CubeProgrammer |
| Virtual pedal, Measure on this PC | not hosted: they need the computer the helper runs on |

## 1. A server

Ubuntu 24.04, 2 to 4 vCPUs, 4 to 8 GB of RAM. Builds and renders take the CPU: size it for how many people use it
at once. To be reachable both inside and outside mainland China, take one in **Hong Kong**:

- **Alibaba Cloud** (ECS or Simple Application Server) or **Tencent Cloud** (Lighthouse), region Hong Kong. Pick
  the CN2 / BGP network when offered: better routes into the mainland.
- A server *in* mainland China needs an ICP filing (ICP备案: a Chinese company or resident, weeks). Hong Kong
  doesn't.
- Not Google Cloud (blocked in China). AWS or Azure Hong Kong work, less evenly from the mainland.

Open ports 22, 80 and 443 in the provider's firewall (security group). setup.sh sets up the server's own.

## 2. A domain

Any registrar: Cloudflare Registrar, Porkbun, Namecheap (a `.com` is ~$10 a year). Not `.cn`: it needs Chinese
real-name verification.

Add an **A record**, e.g. `pedal.example.com` -> the server's IP. On Cloudflare, set it to **DNS only** (grey
cloud): its proxy is often slow or unreachable from mainland China. Wait until `ping pedal.example.com` answers
from the server's IP before step 3: Caddy needs it to get the HTTPS certificate.

## 3. Set it up

On the server:

```sh
git clone https://github.com/buccasam/GuitarPedalSTM32.git /tmp/pedal
sudo sh /tmp/pedal/software/tools/web/deploy/setup.sh pedal.example.com team
```

`team` is the login name; it asks for the password. It installs the packages, the ARM toolchain, the code (in
`/srv/pedal`), the `pedal-web` service and Caddy (HTTPS, the login), and does a first build. Then open
https://pedal.example.com.

A branch other than main: `sudo sh setup.sh pedal.example.com team hosted-mode`. A private repository:
`REPO_URL=https://<token>@github.com/... sudo -E sh setup.sh ...`.

## Updating

```sh
sudo sh /srv/pedal/GuitarPedalSTM32/software/tools/web/deploy/setup.sh pedal.example.com team
```

pulls the code, rebuilds and restarts. Workspaces stay. What a user hasn't saved themselves (stock chains,
envelopes, presets, cpu.json) is the new code's straight away.

`tools/bench/cpu.json` (what each module costs, for the chain editor's "fits" figures) comes with the code: measure
on your own PC (`python tools/bench/bench.py`) and commit it. Users' "Measure on pedal" results stay in their
workspace.

## Looking after it

| | |
|---|---|
| Logs | `journalctl -u pedal-web -f`, `journalctl -u caddy -f` |
| Restart | `sudo systemctl restart pedal-web` |
| Another login | `caddy hash-password`, add `name hash` under `basicauth` in `/etc/caddy/sites/pedal.caddy`, `sudo systemctl reload caddy` |
| Other sites on the server | a file each in `/etc/caddy/sites/<name>.caddy` (`/etc/caddy/Caddyfile` imports them all), then `sudo systemctl reload caddy` |
| Shared samples | WAV/MP3/FLAC files into `/srv/pedal/samples` (`sudo chown -R pedal: /srv/pedal/samples`), then restart |
| Workspaces | `/srv/pedal/workspaces/<id>/`: deleted after 180 days unused (`--expire-days` in `pedal-web.service`) |
| Limits | `--max-live` (live renders at once, 6), `--max-upload-mb` (50); CPU and memory caps in `pedal-web.service` |
| Test from China | ask someone there, or a speed test with mainland locations (e.g. 17ce.com, boce.com) |

## Safety

The server builds chain files and runs the result. With `--hosted` it writes chain files itself, from the
editor's graph checked field by field (`clean_graph` in serve.py, then `js/chaingen.js` under Node), so a page
can't send it C++ of its own. Even so, keep the login on, and the server for this only: the service runs as its
own user, can write only its build folders, render cache and workspaces, and has CPU and memory caps.
