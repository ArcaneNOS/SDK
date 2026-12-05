use chacha20poly1305::aead::{AeadInPlace, KeyInit};
use chacha20poly1305::{ChaCha20Poly1305, Nonce, Tag};
use zeroize::{Zeroize, ZeroizeOnDrop};

const FRAME_SEQUENCE_BYTES: usize = 8;
const FRAME_TAG_BYTES: usize = 16;
const MIN_WIRE_LEN: usize = FRAME_SEQUENCE_BYTES + FRAME_TAG_BYTES;

#[derive(Debug, Clone, PartialEq, Eq, Zeroize, ZeroizeOnDrop)]
pub struct DirectionalKeyMaterial {
    pub(crate) key: [u8; 32],
    pub(crate) nonce_prefix: [u8; 4],
}

impl DirectionalKeyMaterial {
    pub fn new(key: [u8; 32], nonce_prefix: [u8; 4]) -> Self {
        Self { key, nonce_prefix }
    }
}

#[derive(Debug, Clone, Zeroize, ZeroizeOnDrop)]
struct DirectionalAead {
    material: DirectionalKeyMaterial,
    next_sequence: u64,
}

impl DirectionalAead {
    fn new(material: DirectionalKeyMaterial) -> Self {
        Self {
            material,
            next_sequence: 0,
        }
    }

    fn seal(&mut self, plaintext: &[u8]) -> anyhow::Result<Vec<u8>> {
        encrypt_frame_with_material(&self.material, &mut self.next_sequence, plaintext)
    }

    fn open(&mut self, frame: &[u8]) -> anyhow::Result<Vec<u8>> {
        decrypt_frame_with_material(&self.material, &mut self.next_sequence, frame)
    }
}

#[derive(Debug, Clone, Zeroize, ZeroizeOnDrop)]
pub struct SessionAead {
    send: DirectionalAead,
    recv: DirectionalAead,
}

impl SessionAead {
    pub fn new(
        send_key: [u8; 32],
        send_nonce_prefix: [u8; 4],
        recv_key: [u8; 32],
        recv_nonce_prefix: [u8; 4],
    ) -> Self {
        Self {
            send: DirectionalAead::new(DirectionalKeyMaterial::new(send_key, send_nonce_prefix)),
            recv: DirectionalAead::new(DirectionalKeyMaterial::new(recv_key, recv_nonce_prefix)),
        }
    }

    pub fn encrypt_send_frame(&mut self, plaintext: &[u8]) -> anyhow::Result<Vec<u8>> {
        self.send.seal(plaintext)
    }

    pub fn decrypt_recv_frame(&mut self, frame: &[u8]) -> anyhow::Result<Vec<u8>> {
        self.recv.open(frame)
    }

    pub(crate) fn recv_sequence(&self) -> u64 {
        self.recv.next_sequence
    }

    #[cfg(test)]
    pub(crate) fn recv_material(&self) -> DirectionalKeyMaterial {
        self.recv.material.clone()
    }
}

pub(crate) fn encrypt_frame_with_material(
    material: &DirectionalKeyMaterial,
    sequence: &mut u64,
    plaintext: &[u8],
) -> anyhow::Result<Vec<u8>> {
    anyhow::ensure!(
        plaintext.len() <= (u16::MAX as usize).saturating_sub(MIN_WIRE_LEN),
        "plaintext is too large for the wire format"
    );

    let frame_len = FRAME_SEQUENCE_BYTES + plaintext.len() + FRAME_TAG_BYTES;
    let wire_len = u16::try_from(frame_len).expect("frame length already bounded");
    let seq_bytes = sequence.to_be_bytes();
    let nonce = build_nonce(material.nonce_prefix, *sequence);
    let aad = build_aad(wire_len, &seq_bytes);
    let cipher = ChaCha20Poly1305::new((&material.key).into());

    let mut frame = vec![0u8; 2 + frame_len];
    frame[..2].copy_from_slice(&wire_len.to_be_bytes());
    frame[2..2 + FRAME_SEQUENCE_BYTES].copy_from_slice(&seq_bytes);

    let ciphertext_start = 2 + FRAME_SEQUENCE_BYTES;
    let tag_start = ciphertext_start + plaintext.len();
    frame[ciphertext_start..tag_start].copy_from_slice(plaintext);
    let tag = cipher
        .encrypt_in_place_detached(
            Nonce::from_slice(&nonce),
            &aad,
            &mut frame[ciphertext_start..tag_start],
        )
        .map_err(|_| anyhow::anyhow!("failed encrypting AEAD frame"))?;

    frame[tag_start..tag_start + FRAME_TAG_BYTES].copy_from_slice(tag.as_slice());
    *sequence += 1;
    Ok(frame)
}

pub(crate) fn decrypt_frame_with_material(
    material: &DirectionalKeyMaterial,
    expected_sequence: &mut u64,
    frame: &[u8],
) -> anyhow::Result<Vec<u8>> {
    anyhow::ensure!(frame.len() >= 2 + MIN_WIRE_LEN, "frame is too short");

    let wire_len = u16::from_be_bytes([frame[0], frame[1]]) as usize;
    anyhow::ensure!(wire_len >= MIN_WIRE_LEN, "wire length is too short");
    anyhow::ensure!(frame.len() >= 2 + wire_len, "frame is truncated");

    let sequence = u64::from_be_bytes(frame[2..10].try_into().expect("sequence header"));
    anyhow::ensure!(
        sequence == *expected_sequence,
        "unexpected AEAD sequence: expected {}, received {}",
        *expected_sequence,
        sequence
    );

    let ciphertext_len = wire_len - MIN_WIRE_LEN;
    let mut plaintext = frame[10..10 + ciphertext_len].to_vec();
    let tag = Tag::from_slice(&frame[10 + ciphertext_len..10 + ciphertext_len + FRAME_TAG_BYTES]);
    let nonce = build_nonce(material.nonce_prefix, sequence);
    let aad = build_aad(wire_len as u16, &frame[2..10]);
    let cipher = ChaCha20Poly1305::new((&material.key).into());

    cipher
        .decrypt_in_place_detached(Nonce::from_slice(&nonce), &aad, &mut plaintext, tag)
        .map_err(|_| anyhow::anyhow!("failed decrypting AEAD frame"))?;

    *expected_sequence += 1;
    Ok(plaintext)
}

fn build_aad(wire_len: u16, sequence: &[u8]) -> [u8; 10] {
    let mut aad = [0u8; 10];
    aad[..2].copy_from_slice(&wire_len.to_be_bytes());
    aad[2..].copy_from_slice(sequence);
    aad
}

fn build_nonce(nonce_prefix: [u8; 4], sequence: u64) -> [u8; 12] {
    let mut nonce = [0u8; 12];
    nonce[..4].copy_from_slice(&nonce_prefix);
    nonce[4..].copy_from_slice(&sequence.to_be_bytes());
    nonce
}

#[cfg(test)]
mod tests {
    use super::*;

    fn test_material(byte: u8, prefix: [u8; 4]) -> DirectionalKeyMaterial {
        DirectionalKeyMaterial::new([byte; 32], prefix)
    }

    #[test]
    fn aead_round_trips_frames() {
        let material = test_material(0x42, [0xAA, 0xBB, 0xCC, 0xDD]);
        let mut send_sequence = 0;
        let mut recv_sequence = 0;
        let plaintext = b"walk 12 34 56";

        let frame = encrypt_frame_with_material(&material, &mut send_sequence, plaintext)
            .expect("frame should encrypt");
        let decrypted = decrypt_frame_with_material(&material, &mut recv_sequence, &frame)
            .expect("frame should decrypt");

        assert_eq!(decrypted, plaintext);
        assert_eq!(send_sequence, 1);
        assert_eq!(recv_sequence, 1);
    }

    #[test]
    fn nonce_encodes_prefix_and_sequence() {
        let nonce = build_nonce([0x01, 0x02, 0x03, 0x04], 0x0506_0708_0910_1112);
        assert_eq!(&nonce[..4], &[0x01, 0x02, 0x03, 0x04]);
        assert_eq!(&nonce[4..], &[5, 6, 7, 8, 9, 16, 17, 18]);
    }

    #[test]
    fn sequence_mismatch_fails() {
        let material = test_material(0x55, [0x10, 0x11, 0x12, 0x13]);
        let mut send_sequence = 0;
        let mut recv_sequence = 1;
        let frame = encrypt_frame_with_material(&material, &mut send_sequence, b"KEYVALID")
            .expect("frame should encrypt");

        let error = decrypt_frame_with_material(&material, &mut recv_sequence, &frame)
            .expect_err("out-of-order sequence should fail");
        assert!(error.to_string().contains("unexpected AEAD sequence"));
    }

    #[test]
    fn known_frame_matches_transport_format() {
        let material = test_material(0x42, [0x10, 0x20, 0x30, 0x40]);
        let mut sequence = 0;
        let frame = encrypt_frame_with_material(&material, &mut sequence, b"AKA1")
            .expect("frame should encrypt");

        assert_eq!(
            hex::encode(frame),
            "001c0000000000000000f13183f3a0c9e7bbd09c1abb824d54b805efdb59"
        );
    }
}
