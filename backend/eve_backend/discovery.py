"""Announces the backend on the local network with mDNS (service `_eve._tcp`), so the Main board finds it
without a typed IP address. Optional: without the `zeroconf` package the backend runs as before and the
robot uses its saved backend address."""
import asyncio
import logging
import socket

log = logging.getLogger(__name__)

SERVICE_TYPE = "_eve._tcp.local."
CHECK_S = 10  # how often the PC's address is checked, so a new WiFi is announced without a restart


def _local_ipv4() -> list[str]:
    """IPv4 address(es) of this PC to announce: the adapter with the default route (the WiFi or LAN the
    robot is on), else every adapter. Loopback and link-local (169.254, no DHCP) are left out."""
    try:  # works even when the host name does not resolve
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect(("192.0.2.1", 9))  # TEST-NET address: nothing is sent
            ip = s.getsockname()[0]
            if not ip.startswith(("127.", "169.254.", "0.")):
                # Only this one: other adapters (Hyper-V, WSL, VPN) are not reachable from the robot, and it
                # takes the first address it gets.
                return [ip]
    except OSError:
        pass
    found = set()
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            found.add(info[4][0])
    except OSError:
        pass
    return sorted(ip for ip in found if not ip.startswith(("127.", "169.254.")))


class Announcer:
    def __init__(self, port: int):
        self._port = port
        self._zc = None
        self._info = None
        self._addresses: list[str] = []
        self._task = None

    async def start(self) -> None:
        try:
            import zeroconf  # noqa: F401
        except ImportError:
            log.warning("zeroconf not installed (pip install -r requirements.txt): no mDNS announcement, "
                        "the robot needs its saved backend address")
            return
        await self._announce(_local_ipv4())
        self._task = asyncio.create_task(self._watch())

    async def _watch(self) -> None:
        # Zeroconf binds to the adapters and addresses there were when it started: after the PC joins another
        # WiFi it would keep announcing the old address. Start it again whenever the address changes.
        while True:
            await asyncio.sleep(CHECK_S)
            addresses = _local_ipv4()
            if addresses != self._addresses:
                log.info("network address changed: %s -> %s", ", ".join(self._addresses) or "none",
                         ", ".join(addresses) or "none")
                await self._close()
                await self._announce(addresses)

    async def _announce(self, addresses: list[str]) -> None:
        from zeroconf import ServiceInfo
        from zeroconf.asyncio import AsyncZeroconf

        self._addresses = addresses
        if not addresses:
            log.warning("no network address found: no mDNS announcement until this PC joins a network")
            return
        # Lower case, no spaces: the robot's mDNS client did not match the address records otherwise.
        host = (socket.gethostname().split(".")[0] or "pc").lower()
        self._info = ServiceInfo(
            SERVICE_TYPE,
            f"eve-backend-{host}.{SERVICE_TYPE}",
            addresses=[socket.inet_aton(ip) for ip in addresses],
            port=self._port,
            server=f"eve-backend-{host}.local.",
        )
        self._zc = AsyncZeroconf()
        try:
            await self._zc.async_register_service(self._info, allow_name_change=True)
        except Exception:
            log.exception("mDNS announcement failed")
            await self._zc.async_close()
            self._zc = None
            return
        log.info("announced on mDNS as %s, port %d (%s)", SERVICE_TYPE, self._port, ", ".join(addresses))
        log.info("EVE connects to ws://%s:%d. If it does not: the robot must be on the same WiFi, and Windows "
                 "must let Python in (network profile Private, or a firewall rule for TCP %d and UDP 5353)",
                 addresses[0], self._port, self._port)

    async def _close(self) -> None:
        if self._zc is None:
            return
        try:
            await self._zc.async_unregister_service(self._info)
        except Exception:
            pass  # the old network may already be gone
        await self._zc.async_close()
        self._zc = None

    async def stop(self) -> None:
        if self._task:
            self._task.cancel()
        await self._close()
