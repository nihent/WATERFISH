#include "waterfish/move.h"

namespace waterfish {

std::string Move::to_uci() const {
    if (is_none()) return "0000";
    std::string s = square_to_string(from()) + square_to_string(to());
    if (is_promotion()) {
        switch (promo_type()) {
            case KNIGHT: s += 'n'; break;
            case BISHOP: s += 'b'; break;
            case ROOK:   s += 'r'; break;
            case QUEEN:  s += 'q'; break;
            default: break;
        }
    }
    return s;
}

}  // namespace waterfish
