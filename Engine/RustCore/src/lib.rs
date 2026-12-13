use rayon::prelude::*;
use std::ffi::c_int;
use std::slice;

fn hash_cell(x: i32, y: i32, z: i32) -> u32 {
    let mut value = (x as u32).wrapping_mul(1_597_333_677)
        ^ (y as u32).wrapping_mul(3_812_018_017)
        ^ (z as u32).wrapping_mul(2_798_794_159);
    value ^= value >> 16;
    value = value.wrapping_mul(0x7feb_352d);
    value ^= value >> 15;
    value = value.wrapping_mul(0x846c_a68b);
    value ^ (value >> 16)
}

fn random_offset(x: i32, y: i32, z: i32) -> [f32; 3] {
    let seed = hash_cell(x, y, z) as f32 / u32::MAX as f32;
    [
        seed,
        (seed * 1.2154 + 0.173).fract(),
        (seed * 1.3453 + 0.417).fract(),
    ]
}

fn worley(point: [f32; 3], period: i32) -> f32 {
    let cell = [
        point[0].floor() as i32,
        point[1].floor() as i32,
        point[2].floor() as i32,
    ];
    let mut nearest = 3.0_f32;
    for dz in -1..=1 {
        for dy in -1..=1 {
            for dx in -1..=1 {
                let raw = [cell[0] + dx, cell[1] + dy, cell[2] + dz];
                let wrapped = [
                    raw[0].rem_euclid(period),
                    raw[1].rem_euclid(period),
                    raw[2].rem_euclid(period),
                ];
                let offset = random_offset(wrapped[0], wrapped[1], wrapped[2]);
                let delta = [
                    raw[0] as f32 + offset[0] - point[0],
                    raw[1] as f32 + offset[1] - point[1],
                    raw[2] as f32 + offset[2] - point[2],
                ];
                nearest =
                    nearest.min(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2]);
            }
        }
    }
    nearest.sqrt().min(1.732_051) / 1.732_051
}

fn smoothstep(edge0: f32, edge1: f32, value: f32) -> f32 {
    let t = ((value - edge0) / (edge1 - edge0)).clamp(0.0, 1.0);
    t * t * (3.0 - 2.0 * t)
}

/// Fill a contiguous x-major 3D procedural density volume. Returns zero on success.
///
/// # Safety
/// `output` must point to `output_len` writable floats whenever the dimensions
/// are valid and their product does not exceed `output_len`.
#[no_mangle]
pub unsafe extern "C" fn generate_procedural_density_volume(
    output: *mut f32,
    output_len: usize,
    width: u32,
    height: u32,
    depth: u32,
    coverage: f32,
    scale: f32,
) -> c_int {
    if output.is_null()
        || width == 0
        || height == 0
        || depth == 0
        || !coverage.is_finite()
        || !scale.is_finite()
    {
        return 1;
    }
    let Some(voxel_count) = (width as usize)
        .checked_mul(height as usize)
        .and_then(|area| area.checked_mul(depth as usize))
    else {
        return 1;
    };
    if voxel_count > output_len {
        return 1;
    }

    let coverage = coverage.clamp(0.0, 1.0);
    if coverage == 0.0 {
        slice::from_raw_parts_mut(output, voxel_count).fill(0.0);
        return 0;
    }
    let frequency = (scale.clamp(0.000_05, 0.004) * 8192.0)
        .round()
        .clamp(1.0, 32.0) as i32;
    let density = slice::from_raw_parts_mut(output, voxel_count);
    density
        .par_iter_mut()
        .enumerate()
        .for_each(|(index, voxel)| {
            let x = index % width as usize;
            let y = (index / width as usize) % height as usize;
            let z = index / (width as usize * height as usize);
            let point = [
                x as f32 / width as f32 * frequency as f32,
                y as f32 / height as f32 * frequency as f32,
                z as f32 / depth as f32 * frequency as f32,
            ];
            let cellular = 1.0 - worley(point, frequency);
            *voxel = smoothstep(1.0 - coverage, (1.0 - coverage + 0.28).min(1.0), cellular);
        });
    0
}

#[cfg(test)]
mod tests {
    use super::generate_procedural_density_volume;

    #[test]
    fn generates_finite_deterministic_density_and_respects_coverage() {
        let mut first = vec![0.0; 8 * 8 * 8];
        let mut second = vec![0.0; first.len()];
        let status = unsafe {
            generate_procedural_density_volume(first.as_mut_ptr(), first.len(), 8, 8, 8, 0.7, 0.0005)
        };
        assert_eq!(status, 0);
        unsafe {
            assert_eq!(
                generate_procedural_density_volume(
                    second.as_mut_ptr(),
                    second.len(),
                    8,
                    8,
                    8,
                    0.7,
                    0.0005
                ),
                0
            );
        }
        assert_eq!(first, second);
        assert!(first
            .iter()
            .all(|value| value.is_finite() && (0.0..=1.0).contains(value)));
        assert!(first.iter().any(|value| *value > 0.0));

        unsafe {
            assert_eq!(
                generate_procedural_density_volume(
                    first.as_mut_ptr(),
                    first.len(),
                    8,
                    8,
                    8,
                    0.0,
                    0.0005
                ),
                0
            );
        }
        assert!(first.iter().all(|value| *value == 0.0));

        let mut sparse = vec![0.0; 8 * 8 * 8];
        let mut dense = vec![0.0; sparse.len()];
        let mut broad_scale = vec![0.0; sparse.len()];
        let mut fine_scale = vec![0.0; sparse.len()];
        unsafe {
            assert_eq!(
                generate_procedural_density_volume(
                    sparse.as_mut_ptr(),
                    sparse.len(),
                    8,
                    8,
                    8,
                    0.2,
                    0.0005
                ),
                0
            );
            assert_eq!(
                generate_procedural_density_volume(
                    dense.as_mut_ptr(),
                    dense.len(),
                    8,
                    8,
                    8,
                    0.8,
                    0.0005
                ),
                0
            );
            assert_eq!(
                generate_procedural_density_volume(
                    broad_scale.as_mut_ptr(),
                    broad_scale.len(),
                    8,
                    8,
                    8,
                    0.5,
                    0.0001
                ),
                0
            );
            assert_eq!(
                generate_procedural_density_volume(
                    fine_scale.as_mut_ptr(),
                    fine_scale.len(),
                    8,
                    8,
                    8,
                    0.5,
                    0.003
                ),
                0
            );
        }
        assert_ne!(sparse, dense);
        assert_ne!(broad_scale, fine_scale);
    }

    #[test]
    fn rejects_invalid_buffers_and_dimensions() {
        let mut buffer = [0.0; 8];
        unsafe {
            assert_eq!(
                generate_procedural_density_volume(
                    buffer.as_mut_ptr(),
                    buffer.len(),
                    2,
                    2,
                    2,
                    0.5,
                    0.001
                ),
                0
            );
            assert_eq!(
                generate_procedural_density_volume(buffer.as_mut_ptr(), 3, 2, 2, 2, 0.5, 0.001),
                1
            );
            assert_eq!(
                generate_procedural_density_volume(
                    buffer.as_mut_ptr(),
                    buffer.len(),
                    0,
                    1,
                    1,
                    0.5,
                    0.001
                ),
                1
            );
        }
    }
}
