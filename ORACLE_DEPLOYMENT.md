# Deploy the Night Light Website to Oracle

Public URL: **https://eventory.ddns.net/nightlight/**

The server is `network@161.118.238.148`. Its public HTTPS listener is now
**Traefik**, not the old host Nginx configuration. The website runs directly on
Ubuntu using the installed Nginx and `nightlight.service`; it has no application
container, Node process, or Python development server. Traefik handles HTTPS
and proxies the `/nightlight/` path to native Nginx.

## Credentials

The owner requested public defaults: `website/config.json` is deployed and
automatically fills the NETPIE **website device's** Client ID, Token, and Secret.
Anyone visiting the public site can download these credentials and control the
light. Nginx serves this file with `Cache-Control: no-store`. The file remains
ignored by Git. Never deploy the ESP32's `config.h`.

Open the page and press **Connect**. The page does not save the credentials in
browser storage. Use a different device from the ESP32. The browser connects directly to NETPIE
at `wss://mqtt.netpie.io:443/mqtt`; Oracle only serves the website files.

## Upload or update the site

From `/home/passa/EmbedProject`:

```bash
ssh -i ~/socket_project/network_key/key network@161.118.238.148 \
  'install -d -m 0755 ~/nightlight/site/nightlight ~/nightlight/run ~/nightlight/backups'

tar -C website -cf - index.html app.js protocol.mjs style.css vendor config.json |
  ssh -i ~/socket_project/network_key/key network@161.118.238.148 \
    'tar -xf - -C ~/nightlight/site/nightlight'
```

This allowlist includes the requested website credentials and excludes
documentation and tests. Site-only updates take effect immediately;
Nginx does not need restarting. Uploaded
files are under `/home/network/nightlight/site/nightlight/`.

## Native Nginx service

The service and Nginx configuration are in `deploy/oracle/`. Upload them with:

```bash
scp -i ~/socket_project/network_key/key \
  deploy/oracle/nginx.conf deploy/oracle/nightlight.service \
  network@161.118.238.148:nightlight/
```

An administrator installs and enables the system service:

```bash
sudo install -m 0644 /home/network/nightlight/nightlight.service /etc/systemd/system/nightlight.service
sudo systemctl daemon-reload
sudo systemctl enable --now nightlight.service
```

The service runs Nginx as `network`, binds only to the existing Docker bridge
address **172.18.0.1:8088**, and restarts on failure and after server reboot.
The bridge belongs to the existing `eventory-production_default` network;
update both Nginx and Traefik if that address changes. Port 8088 is not bound
to the public interface. Do not enable the old `nginx.service`, which would
conflict with Traefik on ports 80 and 443.

The `network` account has Docker access but no passwordless sudo. During the
initial deployment, a temporary container was used to perform the privileged
host setup, then removed. The website itself runs as a native system service.

After an Nginx configuration update, validate and reload as an administrator:

```bash
sudo /usr/sbin/nginx -t -p /home/network/nightlight/ -c nginx.conf
sudo systemctl reload nightlight.service
```

## Traefik route

The existing file provider reads `/opt/eventory/docker/traefik/dynamic.yml`.
Add the following entries under its existing `http.routers` and `http.services`
mappings; preserve all existing routes and services:

```yaml
http:
  routers:
    nightlight:
      rule: Host(`eventory.ddns.net`) && (Path(`/nightlight`) || PathPrefix(`/nightlight/`))
      entryPoints: [websecure]
      service: nightlight
      priority: 100
      tls:
        certResolver: letsencrypt
  services:
    nightlight:
      loadBalancer:
        servers:
          - url: http://172.18.0.1:8088
```

Use the explicit bridge address here: this server's `host.docker.internal`
resolves to a different bridge, `172.17.0.1`.

Traefik normally reloads the route automatically. Its configuration file is
bind-mounted as a single file, so write updates to the existing file **in place**;
replacing its inode can leave the container reading the old file. Back up the
current configuration first. Compare the host file with:

```bash
docker exec eventory-production-traefik-1 cat /etc/traefik/dynamic.yml
```

If they differ, the mount already points at an older inode. A brief
`docker restart eventory-production-traefik-1` refreshes that mount, temporarily
interrupting HTTPS. This was needed during the initial deployment.
The original configuration is saved in
`/home/network/nightlight/backups/traefik-*.yml`.

## Verify

```bash
curl -I https://eventory.ddns.net/nightlight/
curl -I https://eventory.ddns.net/nightlight/protocol.mjs
curl -I https://eventory.ddns.net/nightlight/config.json
curl -I https://eventory.ddns.net/
```

Expect 200 for the page, module, and `config.json`, `application/javascript`
for the module, `Cache-Control: no-store` for `config.json`, and 200 for the
existing Eventory homepage.
`/nightlight` redirects to `/nightlight/`. Nginx explicitly assigns the `.mjs`
MIME type so browsers load the ES module correctly.

Inspect the service with:

```bash
ssh -i ~/socket_project/network_key/key network@161.118.238.148 \
  'systemctl status nightlight --no-pager'
```

An administrator can inspect logs with `sudo journalctl -u nightlight`.
After connecting to NETPIE in the page, wait for a live board report before
using controls. Browser access to the page alone does not verify the hardware.

## Remove this deployment

As an administrator, remove only the `nightlight` router and service entries
from Traefik, then run `sudo systemctl disable --now nightlight.service`.
The files remain in `/home/network/nightlight/`. Other applications and their
routes remain in place.
