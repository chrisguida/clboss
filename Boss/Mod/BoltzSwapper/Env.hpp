#ifndef BOSS_MOD_BOLTZSWAPPER_ENV_HPP
#define BOSS_MOD_BOLTZSWAPPER_ENV_HPP

#include<cstdint>
#include"Boltz/EnvIF.hpp"

namespace Boss { namespace Mod { class Rpc; }}
namespace S { class Bus; }

namespace Boss { namespace Mod { namespace BoltzSwapper {

/** class Boss::Mod::BoltzSwapper::Env
 *
 * @brief fulfills the `Boltz::EnvIF` interface,
 * using the RPC and log of CLBOSS.
 */
class Env : public Boltz::EnvIF {
public:
	/* The default of `clboss-swap-claim-depth` and the range it
	 * takes.  A swap is only set up when its timeout is 24 blocks
	 * or more away, and a claim is not started within 10 blocks
	 * of the timeout, so a deeper wait would leave swaps to end
	 * at their timeout unclaimed.  */
	static constexpr std::uint32_t default_claim_depth = 3;
	static constexpr std::uint32_t min_claim_depth = 1;
	static constexpr std::uint32_t max_claim_depth = 10;

private:
	S::Bus& bus;
	Boss::Mod::Rpc* rpc;
	/* `clboss-swap-claim-depth`.  */
	std::uint32_t claim_depth;

	void start();

public:
	Env() =delete;
	Env(Env&&) =delete;
	Env(Env const&) =delete;

	explicit
	Env(S::Bus& bus_) : bus(bus_), rpc(nullptr)
			  , claim_depth(default_claim_depth) {
		start();
	}

	/* Boltz::EnvIF.  */
	Ev::Io<std::uint32_t> get_feerate() override;
	Ev::Io<std::string> get_block(std::uint32_t height) override;
	Ev::Io<bool> has_confirmed_output( Bitcoin::TxId txid
					 , std::uint32_t outnum
					 ) override;
	std::uint32_t lockup_confirmations() override {
		return claim_depth;
	}
	Ev::Io<bool> broadcast_tx(Bitcoin::Tx) override;
	Ev::Io<void> logd(std::string) override;
	Ev::Io<void> logi(std::string) override;
	Ev::Io<void> loge(std::string) override;
};

}}}

#endif /* !defined(BOSS_MOD_BOLTZSWAPPER_ENV_HPP) */
