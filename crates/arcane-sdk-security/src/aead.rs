#[derive(Debug, Clone)]
pub struct SessionAead {
    key: [u8; 32],
    send_counter: u64,
    recv_counter: u64,
}

impl SessionAead {
    pub fn new(key: [u8; 32]) -> Self {
        Self {
            key,
            send_counter: 0,
            recv_counter: 0,
        }
    }

    pub fn encrypt_send_frame(&mut self, plaintext: &[u8]) -> anyhow::Result<Vec<u8>> {
        Self::encrypt_frame_with_key(&self.key, 0x00, &mut self.send_counter, plaintext)
    }

    pub fn decrypt_recv_frame(&mut self, frame: &[u8]) -> anyhow::Result<Vec<u8>> {
        Self::decrypt_frame_with_key(&self.key, 0x01, &mut self.recv_counter, frame)
    }

    pub fn encrypt_frame(
        &self,
        direction: u8,
        counter: &mut u64,
        plaintext: &[u8],
    ) -> anyhow::Result<Vec<u8>> {
        Self::encrypt_frame_with_key(&self.key, direction, counter, plaintext)
    }

    pub fn decrypt_frame(
        &self,
        direction: u8,
        counter: &mut u64,
        frame: &[u8],
    ) -> anyhow::Result<Vec<u8>> {
        Self::decrypt_frame_with_key(&self.key, direction, counter, frame)
    }

    fn encrypt_frame_with_key(
        key: &[u8; 32],
        direction: u8,
        counter: &mut u64,
        plaintext: &[u8],
    ) -> anyhow::Result<Vec<u8>> {
        anyhow::ensure!(
            plaintext.len() <= (u16::MAX as usize).saturating_sub(16),
            "plaintext is too large for the wire format"
        );

        let nonce = build_nonce(direction, *counter);
        *counter += 1;

        let mut poly_key = [0u8; 32];
        chacha20_transform(key, &nonce, 0, &mut poly_key);

        let mut ciphertext = plaintext.to_vec();
        chacha20_transform(key, &nonce, 1, &mut ciphertext);

        let mac_data = build_mac_data(&ciphertext);
        let tag = poly1305_compute_tag(&poly_key, &mac_data);

        let wire_len = (ciphertext.len() + tag.len()) as u16;
        let mut frame = Vec::with_capacity(2 + ciphertext.len() + tag.len());
        frame.extend_from_slice(&wire_len.to_be_bytes());
        frame.extend_from_slice(&ciphertext);
        frame.extend_from_slice(&tag);
        Ok(frame)
    }

    fn decrypt_frame_with_key(
        key: &[u8; 32],
        direction: u8,
        counter: &mut u64,
        frame: &[u8],
    ) -> anyhow::Result<Vec<u8>> {
        anyhow::ensure!(frame.len() >= 2 + 16, "frame is too short");
        let wire_len = u16::from_be_bytes([frame[0], frame[1]]) as usize;
        anyhow::ensure!(wire_len >= 16, "wire length is too short");
        anyhow::ensure!(frame.len() >= 2 + wire_len, "frame is truncated");

        let ciphertext_len = wire_len - 16;
        let ciphertext = &frame[2..2 + ciphertext_len];
        let tag = &frame[2 + ciphertext_len..2 + wire_len];

        let nonce = build_nonce(direction, *counter);

        let mut poly_key = [0u8; 32];
        chacha20_transform(key, &nonce, 0, &mut poly_key);

        let mac_data = build_mac_data(ciphertext);
        let expected_tag = poly1305_compute_tag(&poly_key, &mac_data);

        let mut diff = 0u8;
        for index in 0..16 {
            diff |= tag[index] ^ expected_tag[index];
        }
        anyhow::ensure!(diff == 0, "failed decrypting AEAD frame");

        let mut plaintext = ciphertext.to_vec();
        chacha20_transform(key, &nonce, 1, &mut plaintext);

        *counter += 1;
        Ok(plaintext)
    }
}

pub fn build_nonce(direction: u8, counter: u64) -> [u8; 12] {
    let mut nonce = [0u8; 12];
    nonce[0] = direction;
    nonce[4..].copy_from_slice(&counter.to_be_bytes());
    nonce
}

fn build_mac_data(ciphertext: &[u8]) -> Vec<u8> {
    let pad_len = pad16(ciphertext.len());
    let mut mac_data = vec![0u8; ciphertext.len() + pad_len + 16];
    mac_data[..ciphertext.len()].copy_from_slice(ciphertext);
    write_le64(
        &mut mac_data[ciphertext.len() + pad_len..ciphertext.len() + pad_len + 8],
        0,
    );
    write_le64(
        &mut mac_data[ciphertext.len() + pad_len + 8..ciphertext.len() + pad_len + 16],
        ciphertext.len() as u64,
    );
    mac_data
}

fn pad16(len: usize) -> usize {
    (16 - (len & 15)) & 15
}

fn write_le64(dst: &mut [u8], value: u64) {
    dst.copy_from_slice(&value.to_le_bytes());
}

fn chacha20_transform(key: &[u8; 32], nonce: &[u8; 12], counter: u32, data: &mut [u8]) {
    let mut state = [0u32; 16];
    state[0] = 0x6170_7865;
    state[1] = 0x3320_646e;
    state[2] = 0x7962_2d32;
    state[3] = 0x6b20_6574;

    for index in 0..8 {
        let offset = index * 4;
        state[4 + index] = u32::from_le_bytes([
            key[offset],
            key[offset + 1],
            key[offset + 2],
            key[offset + 3],
        ]);
    }

    state[12] = counter;

    for index in 0..3 {
        let offset = index * 4;
        state[13 + index] = u32::from_le_bytes([
            nonce[offset],
            nonce[offset + 1],
            nonce[offset + 2],
            nonce[offset + 3],
        ]);
    }

    let mut offset = 0usize;
    while offset < data.len() {
        let block = chacha20_block(&state);
        let mut keystream = [0u8; 64];
        for index in 0..16 {
            keystream[index * 4..index * 4 + 4].copy_from_slice(&block[index].to_le_bytes());
        }

        let block_len = (data.len() - offset).min(64);
        for index in 0..block_len {
            data[offset + index] ^= keystream[index];
        }

        offset += block_len;
        state[12] = state[12].wrapping_add(1);
    }
}

fn chacha20_block(state: &[u32; 16]) -> [u32; 16] {
    let mut output = *state;

    for _ in 0..10 {
        quarter_round(&mut output, 0, 4, 8, 12);
        quarter_round(&mut output, 1, 5, 9, 13);
        quarter_round(&mut output, 2, 6, 10, 14);
        quarter_round(&mut output, 3, 7, 11, 15);
        quarter_round(&mut output, 0, 5, 10, 15);
        quarter_round(&mut output, 1, 6, 11, 12);
        quarter_round(&mut output, 2, 7, 8, 13);
        quarter_round(&mut output, 3, 4, 9, 14);
    }

    for index in 0..16 {
        output[index] = output[index].wrapping_add(state[index]);
    }

    output
}

fn quarter_round(state: &mut [u32; 16], a: usize, b: usize, c: usize, d: usize) {
    state[a] = state[a].wrapping_add(state[b]);
    state[d] ^= state[a];
    state[d] = state[d].rotate_left(16);

    state[c] = state[c].wrapping_add(state[d]);
    state[b] ^= state[c];
    state[b] = state[b].rotate_left(12);

    state[a] = state[a].wrapping_add(state[b]);
    state[d] ^= state[a];
    state[d] = state[d].rotate_left(8);

    state[c] = state[c].wrapping_add(state[d]);
    state[b] ^= state[c];
    state[b] = state[b].rotate_left(7);
}

fn poly1305_compute_tag(key: &[u8; 32], data: &[u8]) -> [u8; 16] {
    let r0 = u32::from_le_bytes([key[0], key[1], key[2], key[3]]) & 0x0fff_ffff;
    let r1 = ((key[3] as u32 >> 2)
        | ((key[4] as u32) << 6)
        | ((key[5] as u32) << 14)
        | ((key[6] as u32) << 22))
        & 0x0fff_fffc;
    let r2 = ((key[6] as u32 >> 4)
        | ((key[7] as u32) << 4)
        | ((key[8] as u32) << 12)
        | ((key[9] as u32) << 20))
        & 0x0fff_fffc;
    let r3 = ((key[9] as u32 >> 6)
        | ((key[10] as u32) << 2)
        | ((key[11] as u32) << 10)
        | ((key[12] as u32) << 18))
        & 0x0fff_fffc;
    let r4 = ((key[13] as u32) | ((key[14] as u32) << 8) | ((key[15] as u32) << 16)) & 0x00ff_ffff;

    let s1 = r1.wrapping_mul(5);
    let s2 = r2.wrapping_mul(5);
    let s3 = r3.wrapping_mul(5);
    let s4 = r4.wrapping_mul(5);

    let mut h0 = 0u32;
    let mut h1 = 0u32;
    let mut h2 = 0u32;
    let mut h3 = 0u32;
    let mut h4 = 0u32;

    let mut offset = 0usize;
    while offset < data.len() {
        let block_len = (data.len() - offset).min(16);
        let mut block = [0u8; 17];
        block[..block_len].copy_from_slice(&data[offset..offset + block_len]);
        block[block_len] = 1;

        h0 = h0.wrapping_add(
            u32::from_le_bytes([block[0], block[1], block[2], block[3]]) & 0x03ff_ffff,
        );
        h1 = h1.wrapping_add(
            ((block[3] as u32 >> 2)
                | ((block[4] as u32) << 6)
                | ((block[5] as u32) << 14)
                | ((block[6] as u32) << 22))
                & 0x03ff_ffff,
        );
        h2 = h2.wrapping_add(
            ((block[6] as u32 >> 4)
                | ((block[7] as u32) << 4)
                | ((block[8] as u32) << 12)
                | ((block[9] as u32) << 20))
                & 0x03ff_ffff,
        );
        h3 = h3.wrapping_add(
            ((block[9] as u32 >> 6)
                | ((block[10] as u32) << 2)
                | ((block[11] as u32) << 10)
                | ((block[12] as u32) << 18))
                & 0x03ff_ffff,
        );
        h4 = h4.wrapping_add(
            ((block[13] as u32)
                | ((block[14] as u32) << 8)
                | ((block[15] as u32) << 16)
                | ((block[16] as u32) << 24))
                & 0x03ff_ffff,
        );

        let d0 = (h0 as u64 * r0 as u64)
            + (h1 as u64 * s4 as u64)
            + (h2 as u64 * s3 as u64)
            + (h3 as u64 * s2 as u64)
            + (h4 as u64 * s1 as u64);
        let mut d1 = (h0 as u64 * r1 as u64)
            + (h1 as u64 * r0 as u64)
            + (h2 as u64 * s4 as u64)
            + (h3 as u64 * s3 as u64)
            + (h4 as u64 * s2 as u64);
        let mut d2 = (h0 as u64 * r2 as u64)
            + (h1 as u64 * r1 as u64)
            + (h2 as u64 * r0 as u64)
            + (h3 as u64 * s4 as u64)
            + (h4 as u64 * s3 as u64);
        let mut d3 = (h0 as u64 * r3 as u64)
            + (h1 as u64 * r2 as u64)
            + (h2 as u64 * r1 as u64)
            + (h3 as u64 * r0 as u64)
            + (h4 as u64 * s4 as u64);
        let mut d4 = (h0 as u64 * r4 as u64)
            + (h1 as u64 * r3 as u64)
            + (h2 as u64 * r2 as u64)
            + (h3 as u64 * r1 as u64)
            + (h4 as u64 * r0 as u64);

        let mut carry = (d0 >> 26) as u32;
        h0 = d0 as u32 & 0x03ff_ffff;
        d1 += carry as u64;

        carry = (d1 >> 26) as u32;
        h1 = d1 as u32 & 0x03ff_ffff;
        d2 += carry as u64;

        carry = (d2 >> 26) as u32;
        h2 = d2 as u32 & 0x03ff_ffff;
        d3 += carry as u64;

        carry = (d3 >> 26) as u32;
        h3 = d3 as u32 & 0x03ff_ffff;
        d4 += carry as u64;

        carry = (d4 >> 26) as u32;
        h4 = d4 as u32 & 0x03ff_ffff;
        h0 = h0.wrapping_add(carry.wrapping_mul(5));

        carry = h0 >> 26;
        h0 &= 0x03ff_ffff;
        h1 = h1.wrapping_add(carry);

        offset += block_len;
    }

    let mut carry = h1 >> 26;
    h1 &= 0x03ff_ffff;
    h2 = h2.wrapping_add(carry);

    carry = h2 >> 26;
    h2 &= 0x03ff_ffff;
    h3 = h3.wrapping_add(carry);

    carry = h3 >> 26;
    h3 &= 0x03ff_ffff;
    h4 = h4.wrapping_add(carry);

    carry = h4 >> 26;
    h4 &= 0x03ff_ffff;
    h0 = h0.wrapping_add(carry.wrapping_mul(5));

    carry = h0 >> 26;
    h0 &= 0x03ff_ffff;
    h1 = h1.wrapping_add(carry);

    let mut g0 = h0.wrapping_add(5);
    let mut gcarry = g0 >> 26;
    g0 &= 0x03ff_ffff;
    let mut g1 = h1.wrapping_add(gcarry);
    gcarry = g1 >> 26;
    g1 &= 0x03ff_ffff;
    let mut g2 = h2.wrapping_add(gcarry);
    gcarry = g2 >> 26;
    g2 &= 0x03ff_ffff;
    let mut g3 = h3.wrapping_add(gcarry);
    gcarry = g3 >> 26;
    g3 &= 0x03ff_ffff;
    let mut g4 = h4.wrapping_add(gcarry).wrapping_sub(1 << 26);

    let mut mask = (g4 >> 31).wrapping_sub(1);
    g0 &= mask;
    g1 &= mask;
    g2 &= mask;
    g3 &= mask;
    g4 &= mask;
    mask = !mask;
    h0 = (h0 & mask) | g0;
    h1 = (h1 & mask) | g1;
    h2 = (h2 & mask) | g2;
    h3 = (h3 & mask) | g3;
    h4 = (h4 & mask) | g4;

    let mut f0 = h0 as u64 | ((h1 as u64) << 26);
    let mut f1 = (h1 >> 6) as u64 | ((h2 as u64) << 20);
    let mut f2 = (h2 >> 12) as u64 | ((h3 as u64) << 14);
    let mut f3 = (h3 >> 18) as u64 | ((h4 as u64) << 8);

    let s0 = u32::from_le_bytes([key[16], key[17], key[18], key[19]]) as u64;
    let s1 = u32::from_le_bytes([key[20], key[21], key[22], key[23]]) as u64;
    let s2 = u32::from_le_bytes([key[24], key[25], key[26], key[27]]) as u64;
    let s3 = u32::from_le_bytes([key[28], key[29], key[30], key[31]]) as u64;

    f0 += s0;
    carry = (f0 >> 32) as u32;
    f1 += s1 + carry as u64;
    carry = (f1 >> 32) as u32;
    f2 += s2 + carry as u64;
    carry = (f2 >> 32) as u32;
    f3 += s3 + carry as u64;

    let out0 = f0 as u32;
    let out1 = f1 as u32;
    let out2 = f2 as u32;
    let out3 = f3 as u32;

    let mut tag = [0u8; 16];
    tag[0..4].copy_from_slice(&out0.to_le_bytes());
    tag[4..8].copy_from_slice(&out1.to_le_bytes());
    tag[8..12].copy_from_slice(&out2.to_le_bytes());
    tag[12..16].copy_from_slice(&out3.to_le_bytes());
    tag
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn aead_round_trips_frames() {
        let key = [0x42; 32];
        let plaintext = b"walk 12 34 56";
        let session = SessionAead::new(key);
        let mut send_counter = 0;
        let mut recv_counter = 0;

        let frame = session
            .encrypt_frame(0x00, &mut send_counter, plaintext)
            .expect("frame should encrypt");
        let decrypted = session
            .decrypt_frame(0x00, &mut recv_counter, &frame)
            .expect("frame should decrypt");

        assert_eq!(decrypted, plaintext);
    }

    #[test]
    fn nonce_encodes_direction_and_counter() {
        let nonce = build_nonce(0x01, 0x0102_0304_0506_0708);
        assert_eq!(nonce[0], 0x01);
        assert_eq!(&nonce[4..], &[1, 2, 3, 4, 5, 6, 7, 8]);
    }

    #[test]
    fn known_frame_matches_legacy_format() {
        let key = [0x42; 32];
        let plaintext = b"KEYVALID";
        let session = SessionAead::new(key);
        let mut counter = 0;
        let frame = session
            .encrypt_frame(0x01, &mut counter, plaintext)
            .expect("frame should encrypt");

        assert_eq!(
            hex::encode(frame),
            "00186d85db1280f11e534d4d329f05a1eb4229ac73ee51d5d780"
        );
    }
}
