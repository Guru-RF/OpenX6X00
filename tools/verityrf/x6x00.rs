// SPDX-License-Identifier: GPL-3.0-or-later
// OpenX6X00, 2026-12-30. Compiled into the separate VerityRF executable only.
// src/winlink.c owns the radio, PTT interlocks, level control and digital power limit.
use crate::output::{OutputShared, spawn_clock_writer};
use crate::ptt::Ptt;
use crate::resample::Resampler;
use crate::{Input, RATE};
use std::io;
use std::os::fd::FromRawFd;
use std::os::unix::net::UnixDatagram;
use std::sync::{Arc, Mutex};
use std::time::Duration;

const RADIO: u32 = 12000;
const SAMPLES: usize = RADIO as usize / 50; // 20 ms

#[derive(Clone)]
pub struct Bridge {
    socket: Arc<UnixDatagram>,
    keyed: Arc<Mutex<bool>>,
}

impl Ptt for Bridge {
    fn set(&mut self, on: bool) -> io::Result<()> {
        // Serialize edges with the writer. No P or T packets at startup or while idle.
        let mut keyed = self.keyed.lock().unwrap();
        if *keyed != on {
            self.socket
                .send(&[b'P', on as u8, 0, 0])
                .unwrap_or_else(|e| lost(e));
            *keyed = on;
        }
        Ok(())
    }
    fn lead(&self) -> f64 {
        0.080
    }
    fn tail(&self) -> f64 {
        0.020
    }
    fn describe(&self) -> String {
        "OpenX6X00 Winlink socket".into()
    }
}

fn lost(e: io::Error) -> ! {
    // Drop the socket (GUI unkeys). The supervisor retries with a fresh engine.
    eprintln!("VerityRF: Winlink socket: {e}");
    std::process::exit(1)
}

fn capture(socket: &UnixDatagram, input: Arc<Input>, output: Arc<OutputShared>) {
    let mut rx = Resampler::new(RADIO, RATE);
    let mut packet = [0; 4 + 2 * SAMPLES];
    let mut samples = [0.0; SAMPLES];
    while !output.stopped() {
        match socket.recv(&mut packet) {
            Ok(0) => lost(io::ErrorKind::UnexpectedEof.into()),
            Ok(n) if n == packet.len() && packet[..4] == [b'R', 0, SAMPLES as u8, 0] => {
                for (s, pair) in samples.iter_mut().zip(packet[4..].chunks_exact(2)) {
                    *s = i16::from_le_bytes([pair[0], pair[1]]) as f64 / 32768.0;
                }
            }
            Ok(_) => lost(io::ErrorKind::InvalidData.into()),
            // The GUI suspends capture during TX. Keep the engine's sample clock going.
            Err(e) if e.kind() == io::ErrorKind::WouldBlock => {
                samples.fill(0.0);
                input.feed(&[0.0; RATE as usize / 50]);
            }
            Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
            Err(e) => lost(e),
        }
        input.feed(
            &rx.process(&samples)
                .iter()
                .map(|&s| s as f32)
                .collect::<Vec<_>>(),
        );
    }
}

pub fn start(path: &str, input: Arc<Input>) -> (Arc<OutputShared>, Bridge) {
    // SAFETY: socket returns a new descriptor, transferred once on success. Use
    // UnixDatagram's packet I/O on this connected Linux SOCK_SEQPACKET socket.
    let fd = unsafe { libc::socket(libc::AF_UNIX, libc::SOCK_SEQPACKET | libc::SOCK_CLOEXEC, 0) };
    if fd < 0 {
        lost(io::Error::last_os_error());
    }
    let socket = Arc::new(unsafe { UnixDatagram::from_raw_fd(fd) });
    socket.connect(path).unwrap_or_else(|e| lost(e));
    socket
        .set_read_timeout(Some(Duration::from_millis(40)))
        .unwrap();
    socket
        .set_write_timeout(Some(Duration::from_millis(250)))
        .unwrap();
    let [lo, hi] = (RADIO as u16).to_le_bytes();
    socket
        .send(&[b'H', 2, 2, 0, lo, hi, 30, 0])
        .unwrap_or_else(|e| lost(e));
    let bridge = Bridge {
        socket: socket.clone(),
        keyed: Arc::default(),
    };
    let output = OutputShared::new(0.04, RATE as usize / 100, None);
    let shared = output.clone();
    std::thread::spawn(move || capture(&socket, input, shared));

    let writer = bridge.clone();
    let mut tx = Resampler::new(RATE, RADIO);
    spawn_clock_writer(
        output.clone(),
        Some(Box::new(move |x| {
            let keyed = writer.keyed.lock().unwrap();
            if !*keyed {
                return;
            }
            let pcm = tx.process(&x.iter().map(|&s| s as f64).collect::<Vec<_>>());
            let [lo, hi] = (pcm.len() as u16).to_le_bytes();
            let mut packet = vec![b'T', 0, lo, hi];
            for s in pcm {
                packet.extend_from_slice(&((s * 32767.0).round() as i16).to_le_bytes());
            }
            writer.socket.send(&packet).unwrap_or_else(|e| lost(e));
        })),
    );
    output.wait_started(2.0);
    (output, bridge)
}
