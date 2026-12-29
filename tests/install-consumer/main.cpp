#include <termage/termage.hpp>
#include <utility>

static int discard_output(void *, const void *, size_t)
{
    return 0;
}

int main()
{
    termage::Config config;
    config.WriteFn(discard_output).ProtocolOverride(termage::Protocol::Blockfit);
    auto result = termage::Context::Create(config);
    if (!termage_version() || !result)
        return 1;
    termage::Context context = std::move(result).Value();
    auto protocol = context.GetProtocol();
    return context.IsValid() && protocol && protocol.Value() == termage::Protocol::Blockfit ? 0 : 1;
}
