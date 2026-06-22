#!/usr/bin/env python3
"""
W5500 + TMS320F28335 Ethernet Project
PC-Side UDP Test Script

Tests UDP communication with the DSP board running the W5500 driver.
Run this on your PC while the DSP is connected to the same network.

Prerequisites:
    - Python 3.6+
    - DSP board running W5500 firmware (main.c or Simulink model)
    - PC and DSP on the same subnet (192.168.1.x)
    - PC IP should match W5500_REMOTE_IP in w5500_config.h (192.168.1.10)

Usage:
    python test_udp_pc.py
"""

import socket
import struct
import time
import sys

# =====================================================================
# Configuration — must match w5500_config.h on the DSP
# =====================================================================
DSP_IP   = "192.168.1.100"   # W5500_IP (DSP's IP address)
DSP_PORT = 5000              # W5500_LOCAL_PORT
PC_PORT  = 5000              # W5500_REMOTE_PORT
TIMEOUT  = 3.0               # Socket receive timeout (seconds)

# =====================================================================
# Helper Functions
# =====================================================================

def create_socket():
    """Create and bind a UDP socket."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("0.0.0.0", PC_PORT))
    sock.settimeout(TIMEOUT)
    print(f"[OK] Socket bound to 0.0.0.0:{PC_PORT}")
    return sock


def send_floats(sock, float_list):
    """Pack and send a list of float values to the DSP."""
    n = len(float_list)
    data = struct.pack(f"{n}f", *float_list)
    sock.sendto(data, (DSP_IP, DSP_PORT))
    print(f"[TX] Sent {n} floats to {DSP_IP}:{DSP_PORT}")
    print(f"     Values: {float_list}")
    print(f"     Bytes:  {data.hex()}")
    return data


def recv_floats(sock):
    """Receive and unpack float values from the DSP."""
    try:
        data, addr = sock.recvfrom(4096)
        n = len(data) // 4  # 4 bytes per float
        if n > 0:
            values = struct.unpack(f"{n}f", data[:n*4])
            print(f"[RX] Received {n} floats from {addr}")
            print(f"     Values: {list(values)}")
            print(f"     Bytes:  {data.hex()}")
            return list(values), addr
        else:
            print(f"[RX] Received {len(data)} raw bytes from {addr}: {data.hex()}")
            return [], addr
    except socket.timeout:
        print("[RX] Timeout — no response received")
        return None, None


def send_raw_bytes(sock, byte_data):
    """Send raw bytes to the DSP."""
    sock.sendto(byte_data, (DSP_IP, DSP_PORT))
    print(f"[TX] Sent {len(byte_data)} raw bytes to {DSP_IP}:{DSP_PORT}")
    print(f"     Hex: {byte_data.hex()}")


# =====================================================================
# Test Functions
# =====================================================================

def test_echo(sock):
    """Send 4 floats and verify the echo response matches."""
    print("\n" + "="*60)
    print("  ECHO TEST")
    print("="*60)

    test_values = [1.0, 2.5, 3.14159, 42.0]
    send_floats(sock, test_values)

    print("\nWaiting for echo response...")
    response, addr = recv_floats(sock)

    if response is None:
        print("\n[FAIL] No response — check DSP connection")
        return False

    # Compare with tolerance
    passed = True
    for i, (sent, recv) in enumerate(zip(test_values, response)):
        diff = abs(sent - recv)
        status = "OK" if diff < 0.001 else "FAIL"
        print(f"  Float[{i}]: sent={sent:.4f}, recv={recv:.4f}, diff={diff:.6f} [{status}]")
        if diff >= 0.001:
            passed = False

    if passed:
        print("\n[PASS] Echo test passed!")
    else:
        print("\n[FAIL] Echo test failed — data mismatch")
    return passed


def test_burst(sock, count=10):
    """Send multiple packets rapidly and count responses."""
    print("\n" + "="*60)
    print(f"  BURST TEST ({count} packets)")
    print("="*60)

    received = 0
    for i in range(count):
        values = [float(i), float(i*2), float(i*3), float(i*4)]
        send_floats(sock, values)
        time.sleep(0.05)  # 50ms between packets

        response, _ = recv_floats(sock)
        if response is not None:
            received += 1

    print(f"\n[RESULT] Sent: {count}, Received: {received}, "
          f"Loss: {count - received} ({(count-received)/count*100:.1f}%)")
    return received == count


def test_sine_stream(sock, duration=5.0):
    """Send a sine wave stream to the DSP."""
    print("\n" + "="*60)
    print(f"  SINE WAVE STREAM ({duration}s)")
    print("="*60)

    import math
    start = time.time()
    packets_sent = 0
    sample_time = 0.01  # 10ms

    try:
        while time.time() - start < duration:
            t = time.time() - start
            value = math.sin(2 * math.pi * 1.0 * t)  # 1 Hz sine
            send_floats(sock, [value])
            packets_sent += 1
            time.sleep(sample_time)
    except KeyboardInterrupt:
        pass

    elapsed = time.time() - start
    print(f"\n[RESULT] Duration: {elapsed:.2f}s, Packets: {packets_sent}, "
          f"Rate: {packets_sent/elapsed:.1f} pkt/s")


def test_connectivity(sock):
    """Simple ping-like test — send one byte and check for response."""
    print("\n" + "="*60)
    print("  CONNECTIVITY TEST")
    print("="*60)

    send_raw_bytes(sock, b'\xAA')
    print("Waiting for response...")
    response, addr = recv_floats(sock)

    if response is not None or addr is not None:
        print(f"[PASS] DSP responded from {addr}")
        return True
    else:
        print("[FAIL] No response from DSP")
        print("\nTroubleshooting:")
        print(f"  1. Is the DSP powered on and running?")
        print(f"  2. Is the Ethernet cable connected?")
        print(f"  3. Is the DSP IP set to {DSP_IP}?")
        print(f"  4. Is your PC IP set to 192.168.1.10?")
        print(f"  5. Can you ping the DSP? Run: ping {DSP_IP}")
        return False


# =====================================================================
# Main Menu
# =====================================================================

def main():
    print("="*60)
    print("  W5500 + F28335 Ethernet — PC Test Tool")
    print("="*60)
    print(f"\n  DSP Address: {DSP_IP}:{DSP_PORT}")
    print(f"  PC  Address: 0.0.0.0:{PC_PORT}")
    print(f"  Timeout:     {TIMEOUT}s\n")

    try:
        sock = create_socket()
    except OSError as e:
        print(f"[ERROR] Could not bind socket: {e}")
        print(f"  Another program may be using port {PC_PORT}.")
        sys.exit(1)

    try:
        while True:
            print("\n" + "-"*40)
            print("  Menu:")
            print("  1) Connectivity test (simple ping)")
            print("  2) Echo test (send 4 floats, verify echo)")
            print("  3) Burst test (10 rapid packets)")
            print("  4) Sine wave stream (5 seconds)")
            print("  5) Send custom floats")
            print("  6) Listen for incoming data")
            print("  q) Quit")
            print("-"*40)

            choice = input("Select: ").strip().lower()

            if choice == '1':
                test_connectivity(sock)
            elif choice == '2':
                test_echo(sock)
            elif choice == '3':
                test_burst(sock)
            elif choice == '4':
                test_sine_stream(sock)
            elif choice == '5':
                raw = input("Enter floats (comma-separated): ")
                try:
                    values = [float(x.strip()) for x in raw.split(',')]
                    send_floats(sock, values)
                    print("Waiting for response...")
                    recv_floats(sock)
                except ValueError:
                    print("[ERROR] Invalid input. Use format: 1.0, 2.5, 3.14")
            elif choice == '6':
                print("Listening for incoming data (Ctrl+C to stop)...")
                try:
                    while True:
                        recv_floats(sock)
                except (KeyboardInterrupt, socket.timeout):
                    print("\nStopped listening.")
            elif choice in ('q', 'quit', 'exit'):
                break
            else:
                print("Invalid choice. Try again.")

    except KeyboardInterrupt:
        print("\n\nInterrupted by user.")
    finally:
        sock.close()
        print("[OK] Socket closed. Goodbye!")


if __name__ == "__main__":
    main()
