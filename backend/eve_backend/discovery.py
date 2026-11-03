"""Announces the backend on the local network with mDNS (service `_eve._tcp`), so the Main board finds it
without a typed IP address. Optional: without the `zeroconf` package the backend runs as before and the
robot uses its saved backend address."""
import logging
import socket

log = logging.getLogger(__name__)

SERVICE_TYPE = "_eve._tcp.local."


def _local_ipv4() -> list[str]:
    """IPv4 addresses of this PC, loopback excluded (one per network adapter)."""
    found = set()
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            found.add(info[4][0])
    except OSError:
        pass
    try:  # the adapter with the default route; works even when the host name does not resolve
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect(("192.0.2.1", 9))  # TEST-NET address: nothing is sent
            found.add(s.getsockname()[0])
    except OSError:
        pass
    return sorted(ip for ip in found if not ip.startswith("127."))


class Announcer:
    def __init__(self, port: int):
        self._port = port
        self._zc = None
        self._info = None

    async def start(self) -> None:
        try:
            from zeroconf import ServiceInfo
            from zeroconf.asyncio import AsyncZeroconf
        except ImportError:
            log.warning("zeroconf not installed (pip install -r requirements.txt): no mDNS announcement, "
                        "the robot needs its saved backend address")
            return
        addresses = _local_ipv4()
        if not addresses:
            log.warning("no network address found: no mDNS announcement")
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

    async def stop(self) -> None:
        if self._zc is None:
            return
        await self._zc.async_unregister_service(self._info)
        await self._zc.async_close()
