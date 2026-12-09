#include <fuhgame/core/random_stream.hpp>
#include <fuhglgraphics/io/binary.hpp>

namespace fuhgame {

RandomStream::RandomStream(std::uint64_t sessionSeed, std::string_view streamName)
    : generator_(sessionSeed ^ fuhglgraphics::io::fnv1a(
          reinterpret_cast<const unsigned char*>(streamName.data()), streamName.size())) {}

} // namespace fuhgame
