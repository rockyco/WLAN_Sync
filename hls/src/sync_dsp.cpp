// wlansync: the helpers more than one process calls: the trailer word, the CORDIC angle, the NCO rotation.
#include "wlansync_internal.h"
#include "wlansync_tables.h"

ap_uint<WORD_WIDTH> trailer_status_word(int status, index_t start, ap_int<TIMING_WIDTH> timing) {
    ap_uint<WORD_WIDTH> word = 0;
    word.range(WORD_WIDTH - 1, STATUS_LSB) = status;
    word.range(STATUS_LSB - 1, TIMING_LSB) = timing.range(TIMING_WIDTH - 1, 0);
    word.range(TIMING_LSB - 1, 0) = start.range(TIMING_LSB - 1, 0);
    return word;
}

ap_uint<WORD_WIDTH> sign_extend_word(ap_int<INC_WIDTH> value) {
    ap_int<WORD_WIDTH> wide = value;
    return ap_uint<WORD_WIDTH>(wide);
}

// angle(re + j im) in turns, raw ANG: normalise by a power of two, fold, CORDIC_STEPS vectoring steps
ap_int<ANGLE_FRAC> cordic_angle(ap_int<CORDIC_IN_WIDTH> value_re, ap_int<CORDIC_IN_WIDTH> value_im) {
    if (value_re == 0 && value_im == 0) {
        return 0;
    }
    ap_uint<CORDIC_IN_WIDTH> abs_re = value_re < 0 ? ap_uint<CORDIC_IN_WIDTH>(-value_re) : ap_uint<CORDIC_IN_WIDTH>(value_re);
    ap_uint<CORDIC_IN_WIDTH> abs_im = value_im < 0 ? ap_uint<CORDIC_IN_WIDTH>(-value_im) : ap_uint<CORDIC_IN_WIDTH>(value_im);
    ap_uint<CORDIC_IN_WIDTH> larger = abs_re > abs_im ? abs_re : abs_im;
    int bit_len = CORDIC_IN_WIDTH - larger.countLeadingZeros();
    int shift = bit_len - (CORDIC_WIDTH - CORDIC_HEADROOM);
    ap_int<CORDIC_VEC_WIDTH> vec_re;
    ap_int<CORDIC_VEC_WIDTH> vec_im;
    if (shift > 0) {
        vec_re = ap_int<CORDIC_VEC_WIDTH>(value_re >> shift);
        vec_im = ap_int<CORDIC_VEC_WIDTH>(value_im >> shift);
    } else {
        vec_re = ap_int<CORDIC_VEC_WIDTH>(value_re << (-shift));
        vec_im = ap_int<CORDIC_VEC_WIDTH>(value_im << (-shift));
    }
    const ap_int<ANGLE_ACC_WIDTH> half_turn = ap_int<ANGLE_ACC_WIDTH>(1) << (ANGLE_FRAC - 1);
    ap_int<ANGLE_ACC_WIDTH> angle = 0;
    if (vec_re < 0) {
        angle = vec_im >= 0 ? half_turn : ap_int<ANGLE_ACC_WIDTH>(-half_turn);
        vec_re = -vec_re;
        vec_im = -vec_im;
    }
cordic_iter:
    for (int k = 0; k < CORDIC_STEPS; ++k) {
        ap_int<CORDIC_VEC_WIDTH> step_re = vec_re >> k;
        ap_int<CORDIC_VEC_WIDTH> step_im = vec_im >> k;
        if (vec_im > 0) {
            vec_re = vec_re + step_im;
            vec_im = vec_im - step_re;
            angle = angle + CORDIC_ATAN[k];
        } else {
            vec_re = vec_re - step_im;
            vec_im = vec_im + step_re;
            angle = angle - CORDIC_ATAN[k];
        }
    }
    return ap_int<ANGLE_FRAC>(angle);           // wrap into [-1/2, 1/2) turn
}

// y exp(-j 2 pi phase): the NCO address rounded to NCO_BITS, the sin / cos table, the product rounded to rot_t
void nco_rotate(filt_raw_t src_re, filt_raw_t src_im, ap_uint<INC_WIDTH> phase, rot_raw_t& out_re, rot_raw_t& out_im) {
    ap_uint<INC_WIDTH + 1> half_step = ap_uint<INC_WIDTH + 1>(1) << (INC_WIDTH - NCO_BITS - 1);
    ap_uint<INC_WIDTH + 1> rounded = ap_uint<INC_WIDTH + 1>(phase) + half_step;
    ap_uint<NCO_BITS> addr = rounded.range(INC_WIDTH - 1, INC_WIDTH - NCO_BITS);
    trig_raw_t cosine = NCO_COS[addr];
    trig_raw_t sine = NCO_SIN[addr];
    ap_fixed<ROT_PROD_WIDTH, ROT_PROD_INT> prod_re;     // the derotation's product: filt_t x trig_t, exact
    ap_fixed<ROT_PROD_WIDTH, ROT_PROD_INT> prod_im;
    prod_re.range() = ap_int<ROT_PROD_WIDTH>(src_re * cosine + src_im * sine);
    prod_im.range() = ap_int<ROT_PROD_WIDTH>(src_im * cosine - src_re * sine);
    rot_t rot_re = prod_re;
    rot_t rot_im = prod_im;
    out_re = rot_re.range();
    out_im = rot_im.range();
}
