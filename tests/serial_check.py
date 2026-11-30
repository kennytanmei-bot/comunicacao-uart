"""Executa os casos de teste na FRDM-KL25Z e salva o tráfego da porta serial."""

import argparse
from datetime import datetime
from pathlib import Path
import re
import time

import serial


ROOT = Path(__file__).resolve().parents[1]
TX_HEADER = re.compile(rb"\[TX\] ciclo=(\d+) t_ms=(\d+) pacotes=(\d+)\r\n")
RX_STATE = re.compile(rb"\[RX\] (ABERTO|FECHADO) t_ms=(\d+)\r\n")


class TestFailure(Exception):
    """Uma saída medida divergiu do requisito."""


def require(condition, description):
    if not condition:
        raise TestFailure(description)


class SerialSession:
    def __init__(self, port, log):
        self.port = port
        self.log = log
        self.started = time.monotonic()
        self.pending = bytearray()

    def record(self, message):
        entry = f"{time.monotonic() - self.started:8.3f} s  {message}"
        print(entry, flush=True)
        print(entry, file=self.log, flush=True)

    def send(self, data):
        self.port.write(data)
        self.port.flush()
        self.record(f"PC -> PLACA  {data!r}")

    def read_line(self, timeout):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.pending.extend(self.port.read_until(b"\n"))
            if self.pending.endswith(b"\n"):
                line = bytes(self.pending)
                self.pending.clear()
                self.record(f"PLACA -> PC  {line!r}")
                return line
        return None

    def expect(self, expected, timeout=1.0):
        received = self.read_line(timeout)
        require(received == expected, f"Esperado {expected!r}, recebido {received!r}")

    def wait_for_boot(self, banner):
        self.port.reset_input_buffer()
        self.record("Pressione RESET na placa agora. Aguardando a mensagem de início.")
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            if self.read_line(min(0.5, deadline - time.monotonic())) == banner:
                return
        raise TestFailure(f"O firmware não enviou {banner!r} após o reset.")


def test_echo(link):
    link.wait_for_boot(b"Echo Bot pronto. Envie uma linha.\r\n")

    link.send(b"Hello World!\r")
    link.expect(b"Echo: Hello World!\r\n")
    link.record("CT1 PASS - eco básico")

    link.send(b"\r\n")
    link.expect(b"Echo: \r\n")
    require(link.read_line(0.25) is None, "CRLF produziu eco adicional.")
    link.record("CT2 PASS - linha vazia com um único eco")

    long_line = b"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    link.send(long_line + b"\n")
    link.expect(b"Echo: " + long_line[:31] + b" [truncada]\r\n")
    link.send(b"ok\r\n")
    link.expect(b"Echo: ok\r\n")
    require(link.read_line(0.25) is None, "O restante da linha vazou para outro eco.")
    link.record("CT3 PASS - truncamento em 31 bytes e recuperação")


def check_rx_dump(link, expected):
    link.expect(f"[RX_DADOS] bytes={len(expected)} descartados=0 erro=0\r\n".encode())
    for offset in range(0, len(expected), 16):
        chunk = expected[offset:offset + 16]
        ascii_view = bytes(byte if 32 <= byte <= 126 else ord(".") for byte in chunk)
        link.expect(b"[HEX] " + chunk.hex(" ").upper().encode() + b" |" +
                    ascii_view + b"|\r\n")


def test_async(link):
    link.wait_for_boot(b"[BOOT] UART Async API FRDM-KL25Z\r\n")
    initial = RX_STATE.fullmatch(link.read_line(1.0) or b"")
    require(initial is not None and initial[1] == b"FECHADO", "RX inicial devia estar fechado.")
    payload = b"Hello\r\n" + bytes(range(36)) + b"\x7f\xff"
    device_times = []
    pc_times = []

    for cycle in range(1, 5):
        header = TX_HEADER.fullmatch(link.read_line(6.0) or b"")
        require(header is not None, f"Cabeçalho TX ausente no ciclo {cycle}.")
        pc_times.append(time.monotonic())
        number, device_time, packets = map(int, header.groups())
        require((number, packets) == (cycle, cycle), f"Pacotes incorretos no ciclo {cycle}.")
        device_times.append(device_time)
        for packet in range(1, packets + 1):
            link.expect(f"[PACOTE] ciclo={cycle} indice={packet}/{packets}\r\n".encode())

        if cycle == 2:
            check_rx_dump(link, payload)
        if cycle == 4:
            check_rx_dump(link, b"")

        state = RX_STATE.fullmatch(link.read_line(1.0) or b"")
        expected_state = b"ABERTO" if cycle % 2 else b"FECHADO"
        require(state is not None and state[1] == expected_state,
                f"Estado de RX divergente no ciclo {cycle}.")
        if cycle == 1:
            time.sleep(0.2)
            link.send(payload[:7])
            time.sleep(0.05)
            link.send(payload[7:])
            require(link.read_line(0.3) is None, "A placa transmitiu durante a janela RX.")
        if cycle == 2:
            time.sleep(0.2)
            link.send(b"IGNORADO")

    link.record("CT1 PASS - quatro rajadas com contagem e índices corretos")
    link.record("CT2 PASS - 45 bytes íntegros em RX, sem captura fora da janela")
    device_periods = [end - start for start, end in zip([0] + device_times, device_times)]
    pc_periods = [end - start for start, end in zip(pc_times, pc_times[1:])]
    require(all(abs(period - 5000) <= 50 for period in device_periods),
            f"Períodos da placa fora de 5000 ± 50 ms: {device_periods}")
    require(all(abs(period - 5.0) <= 0.35 for period in pc_periods),
            f"Períodos no PC fora de 5,0 ± 0,35 s: {pc_periods}")
    link.record(f"CT3 PASS - intervalos da placa em ms {device_periods}")
    link.record(f"Intervalos medidos no PC em s {[round(period, 3) for period in pc_periods]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=("echo_bot", "async_api"))
    parser.add_argument("port", help="Porta serial da placa, por exemplo COM5.")
    args = parser.parse_args()
    timestamp = datetime.now().astimezone()
    directory = ROOT / "docs" / "evidence" / args.stage
    directory.mkdir(parents=True, exist_ok=True)
    path = directory / f"serial-{timestamp:%Y%m%d-%H%M%S-%f}.txt"
    with path.open("x", encoding="utf-8") as log:
        print(f"{timestamp.isoformat()}  {args.stage}  {args.port}  115200 8N1", file=log)
        try:
            with serial.Serial(args.port, 115200, timeout=0.1, write_timeout=1) as port:
                link = SerialSession(port, log)
                test = test_echo if args.stage == "echo_bot" else test_async
                test(link)
                link.record("RESULTADO PASS")
        except (TestFailure, serial.SerialException) as error:
            print(f"RESULTADO FAIL - {error}", file=log)
            print(f"RESULTADO FAIL - {error}")
            print(f"Log salvo em {path}")
            return 1
    print(f"Log salvo em {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
