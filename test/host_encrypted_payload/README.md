# Encrypted payload receive/forwarding regression

This standalone host test compiles the real `Mesh.cpp`, `Dispatcher.cpp`,
`Packet.cpp` and `Utils.cpp`. It needs CMake and a C++17 compiler, no hardware
or downloaded test framework.

```sh
cmake -S test/host_encrypted_payload -B out/encrypted-payload-tests
cmake --build out/encrypted-payload-tests --config Debug
ctest --test-dir out/encrypted-payload-tests -C Debug --output-on-failure
```

On Windows, run from a Visual Studio developer shell with CMake available,
or use the bundled CMake executable. Tested with Visual Studio 2022/MSVC.

The test calls the real `Mesh::onRecvPacket()` for 15,540 combinations:
seven encrypted V1 types, four route types (including transport codes),
three path hash widths, and every payload length from 0 through 184.
It checks rejection before routing hooks/dedup/peer lookup and confirms
that complete blocks still produce a forwarding action without a known key.
Malformed packets addressed locally are checked too. Additional checks cover
unaffected non-encrypted/custom types, ACK routing and future-version handling.

Stream/AES/SHA256 use the existing host mocks; identity cryptographic methods
fail the test if called. These are structural/routing tests, not cryptographic
or RF validation. Removing the receive guard must make the suite fail.
