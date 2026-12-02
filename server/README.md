# NHL 3 on 3 dedicated server

The community server that online play connects to. It is one small Python process (standard
library only, Python 3.9+) that replaces EA's servers:

| Part | Port | What it does |
|---|---|---|
| Lobby | TCP 10901, 30380, 42127 | Sign-in, quick match, created sessions and game membership |
| Tunnel | UDP 3670 | Gives each game a virtual address (`10.66.x.y`) and forwards all traffic between players, so nobody forwards ports |
| Lockstep relay host | UDP 3670 | In team play (3–8 consoles), combines every console's input into frames, so no player is the host |

The server is taken unchanged from [3on3ArcadeRecomp](https://github.com/startupandhold/3on3ArcadeRecomp)
by startupandhold (MIT, commit `fa2120f`), which this port's online client
(`src/nhl3on3_net.cpp`, `src/nhl3on3_lockstep_relay.cpp`, `src/nhl3on3_team_lobby.cpp`) is
ported from. Its protocol v2 (`PROTOCOL_V2.md`) only adds optional fields, so this port's v1
client works with it; `selftest.py` checks both versions.

Lobby and matchmaking state lives in memory: run exactly **one** server process.

## Hosting on Oracle Cloud (free ARM instance)

The server needs very little: 1 OCPU and 6 GB of memory is far more than enough, and fits in
Oracle's Always Free Ampere A1 allowance (2 OCPUs and 12 GB in total since June 2026), along with
the 10 TB a month of outbound data that comes with it.

> [!TIP]
> On a free-only account, Oracle may reclaim an Always Free instance that stays idle (CPU,
> network and memory all under 20% over 7 days), which a quiet game server easily is. Upgrading
> the account to Pay As You Go avoids that and makes it easier to get an A1 instance, and Always
> Free resources stay free. If you upgrade, add a budget alert (**Billing › Budgets**, alert at
> $1) so a mistake can't cost you money.

### 1. Create the instance

In the Oracle Cloud console, **Compute › Instances › Create instance**:

- **Region:** the one nearest your players. Every packet of every match goes through the server,
  so the server's location sets everyone's ping.
- **Image:** Canonical Ubuntu 24.04 (or 22.04). Oracle Linux 9 works too; Oracle Linux 8's
  Python is too old.
- **Shape:** Ampere › `VM.Standard.A1.Flex`, 1 OCPU, 6 GB.
- **Networking:** a public subnet with **Assign a public IPv4 address** on. If you may rebuild
  the instance later, use a *reserved* public IP so the address players use never changes.
- **SSH keys:** upload your public key (or let it make a pair and save the private key).

Note the instance's **public IP address**.

### 2. Open the ports in the VCN

**Networking › Virtual cloud networks ›** your VCN **› Security Lists › Default Security List ›
Add Ingress Rules**, with source CIDR `0.0.0.0/0`:

| IP protocol | Destination port range |
|---|---|
| TCP | `10901,30380,42127` |
| UDP | `3670` |

(`setup.sh` opens the same ports in the instance's own firewall. Both are needed, and a missing
one is the usual reason players can't connect.)

### 3. Install the server

From this repository's folder on your PC (PowerShell), copy the `server` folder over:

```powershell
scp -r server ubuntu@<public IP>:~/
```

Then sign in and run the setup script with the public IP:

```powershell
ssh ubuntu@<public IP>
```

```sh
sudo bash ~/server/deploy/oracle/setup.sh <public IP>
```

It installs the server to `/opt/nhl3on3-server`, opens the ports in the instance firewall
(iptables, firewalld or ufw), and runs it as the `nhl3on3-server` systemd service, which starts
at boot and restarts if it stops. It runs as a throwaway user that can't write anywhere
(`deploy/oracle/nhl3on3-server.service`).

### 4. Check it

The log should show `public address <your IP>; lobby tcp 10901,30380,42127; tunnel udp ...`:

```sh
journalctl -u nhl3on3-server -f
```

Then, from your PC, run the self-test against it. It signs in fake players, tunnels packets,
makes a ranked 1 vs 1 and a team play game and runs relay frames. It should end with `PASS`.
Run it while nobody is playing, because its fake players would land in real players' games.

```powershell
python server/selftest.py <public IP>
```

### 5. Point the game at it

Each player sets these in `nhl3on3.toml`:

```toml
online = true
online_server = "<public IP or a domain name pointing at it>"
online_tunnel = true
```

To make your server the default for everyone, change the default of `online_server` in
`src/nhl3on3_net.cpp` and in the shipped `nhl3on3.toml`. A domain name (an `A` record pointing
at the IP) lets you move the server later without every player changing their settings.

### Updating and running it

- **Update:** copy the new `server` folder over as in step 3 and run `setup.sh` again. It
  reinstalls the files and restarts the service.
- **Restarts take up to 4 minutes when matches are running.** On stop the server takes no new
  games and lets team play relay matches finish (at most 240 s); ranked 1 vs 1 games usually
  survive a short restart because the tunnel re-registers on its own. Restart when nobody is
  playing.
- **Logs:** `journalctl -u nhl3on3-server`. A status line (players, games, tunnel peers, relay
  matches, desyncs, …) is logged whenever it changes, at most once a minute. For every lobby
  request, set `LOG_LEVEL=DEBUG` in `/etc/nhl3on3-server.env` and restart.
- **Stop it:** `sudo systemctl disable --now nhl3on3-server`.

## Hosting on your own PC with Tailscale (free, friends only)

No router changes and no card: the server runs on your Windows PC, and players reach it over
[Tailscale](https://tailscale.com). It only plays while your PC is on.

1. **Install Tailscale** on your PC and sign in. Each player does the same on theirs.
2. **Share your PC with each player:** in the [Tailscale admin console](https://login.tailscale.com/admin/machines),
   open your PC's **⋯** menu › **Share…** and send them the link. They accept it in their own
   Tailscale account and see your PC at its `100.x.y.z` address. Sharing also gives them
   access to anything else on your PC that Windows Firewall lets in from Tailscale, such as
   shared folders, so share only with people you trust.
3. **Allow the ports** once, from an administrator PowerShell. The rules accept Tailscale
   addresses (`100.64.0.0/10`) only:

   ```powershell
   powershell -ExecutionPolicy Bypass -File server\deploy\windows\open-firewall.ps1
   ```

   (`-Remove` takes the rules away again.)
4. **Start the server** whenever you want to play. It prints the address to use and listens on
   your Tailscale address only:

   ```powershell
   powershell -ExecutionPolicy Bypass -File server\deploy\windows\start-server.ps1
   ```

   It needs [Python](https://www.python.org/downloads/) 3.9 or newer. Ctrl+C stops it.
5. **Point every game at it**, yours too, in `nhl3on3.toml` next to `nhl3on3.exe`:

   ```toml
   online = true
   online_server = "<your 100.x.y.z address>"
   online_tunnel = true
   online_gamertag = "YourName"
   ```

To check a player can reach it, run `python server/selftest.py <your 100.x.y.z address>` on
their PC (with a copy of this `server` folder) while nobody is playing. It should end with `PASS`.

## Other ways to host it

- **Your own PC with port forwarding** (anyone can join with your public IP):
  `python server/nhl3on3_server.py --public-ip <your public IP>`, with TCP 10901, 30380, 42127
  and UDP 3670 forwarded to it. This doesn't work if your provider uses CGNAT, and it exposes
  your home IP.
- **Docker**, on any VPS:

  ```sh
  docker build -t nhl3on3-server server
  docker run -d --restart unless-stopped -p 10901:10901 -p 30380:30380 -p 42127:42127 \
    -p 3670:3670/udp -e PUBLIC_IP=<address> nhl3on3-server
  ```

- **Fly.io** (about $4 a month with the dedicated IPv4 that UDP needs): `fly.toml` is upstream's
  config. Change `app` (it names upstream's own server) and `primary_region`, then
  `fly apps create <name>`, `fly ips allocate-v4` and `fly deploy --ha=false`. On Fly the
  server finds its public address and the players' addresses by itself.

## Tests and protocol

- `python -m unittest server/test_server.py`: offline tests of the tunnel, relay and lobby.
- `python server/selftest.py [host]`: the end-to-end test against a running server.
- Protocol: the lobby frames are documented at the top of `lobby.py`, the tunnel and relay
  packets at the top of `tunnel.py`, and the v2 additions in `PROTOCOL_V2.md`.
- There are no accounts: anyone with the address can play, like the original quick match. The
  server limits packets per tunnel address (600/s), new registrations (50/s, 5/s per IP), lobby
  connections (16 per IP) and chat (5 lines per 2 s).
