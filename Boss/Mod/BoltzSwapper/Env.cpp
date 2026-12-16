#include"Bitcoin/Tx.hpp"
#include"Boss/Mod/BoltzSwapper/Env.hpp"
#include"Boss/Mod/Rpc.hpp"
#include"Boss/Msg/Init.hpp"
#include"Boss/Msg/ManifestOption.hpp"
#include"Boss/Msg/Manifestation.hpp"
#include"Boss/Msg/Option.hpp"
#include"Boss/log.hpp"
#include"Ev/Io.hpp"
#include"Ev/yield.hpp"
#include"Jsmn/Object.hpp"
#include"Json/Out.hpp"
#include"S/Bus.hpp"
#include"Util/stringify.hpp"

namespace Boss { namespace Mod { namespace BoltzSwapper {

void Env::start() {
	bus.subscribe<Msg::Init
		     >([this](Msg::Init const& init) {
		rpc = &init.rpc;
		return Ev::lift();
	});
	bus.subscribe<Msg::Manifestation
		     >([this](Msg::Manifestation const& _) {
		return bus.raise(Msg::ManifestOption{
			"clboss-swap-claim-depth", Msg::OptionType_Int,
			Json::Out::direct(std::int64_t(default_claim_depth)),
			"How many confirmations the lockup transaction of "
			"a swap must have in this node's own chain before "
			"CLBOSS claims it, which reveals the preimage.  "
			"From 1 to 10; the default is 3."
		});
	});
	bus.subscribe<Msg::Option
		     >([this](Msg::Option const& o) {
		if (o.name != "clboss-swap-claim-depth")
			return Ev::lift();
		auto v = double(default_claim_depth);
		if (o.value.is_number())
			v = double(o.value);
		if ( !o.value.is_number()
		  || v != double(std::int64_t(v))
		  || v < double(min_claim_depth)
		  || v > double(max_claim_depth)
		   )
			return Boss::log( bus, Warn
					, "BoltzSwapper: "
					  "clboss-swap-claim-depth: not a "
					  "whole number from %u to %u; "
					  "using %u."
					, unsigned(min_claim_depth)
					, unsigned(max_claim_depth)
					, unsigned(default_claim_depth)
					);
		claim_depth = std::uint32_t(v);
		return Boss::log( bus, Info
				, "BoltzSwapper: Swaps are claimed once the "
				  "lockup has %u confirmations."
				, unsigned(claim_depth)
				);
	});
}

Ev::Io<std::uint32_t> Env::get_feerate() {
	return Ev::yield().then([this]() {
		/* Should not happen.  */
		if (!rpc)
			return Ev::lift<std::uint32_t>(2000);

		return rpc->command("feerates"
				   , Json::Out()
					.start_object()
						.field("style", "perkw")
					.end_object()
		).then([this](Jsmn::Object res) {
			try {
				auto rate = res["perkw"]["opening"];
				return Ev::lift<std::uint32_t>(double(rate));
			} catch (Jsmn::TypeError const& _) {
				auto msg = std::string(
					"BoltzSwapper::Env: unexpected "
					"feerates response: "
				) + Util::stringify(res);
				return Boss::log(bus, Warn, "%s", msg.c_str())
					.then([]() {
						return Ev::lift<std::uint32_t>(
							2000
						);
					});
			}
		});
	});
}

Ev::Io<std::string> Env::get_block(std::uint32_t height) {
	return Ev::yield().then([this, height]() {
		/* Should not happen.  */
		if (!rpc)
			return Ev::lift(std::string());

		/* The bitcoin backend plugin's command; "block" is
		 * null past our node's tip.  */
		return rpc->command( "getrawblockbyheight"
				   , Json::Out()
					.start_object()
						.field("height", height)
					.end_object()
		).then([](Jsmn::Object res) {
			if (!res.has("block") || !res["block"].is_string())
				return Ev::lift(std::string());
			return Ev::lift(std::string(res["block"]));
		}).catching<RpcError>([](RpcError const& _) {
			return Ev::lift(std::string());
		});
	});
}

Ev::Io<bool> Env::has_confirmed_output( Bitcoin::TxId txid
				      , std::uint32_t outnum
				      ) {
	auto txid_str = std::string(txid);
	return Ev::yield().then([this, txid_str, outnum]() {
		/* Should not happen.  */
		if (!rpc)
			return Ev::lift(false);

		/* Spent outputs included: the wallet may have spent
		 * the claim before this looks.  */
		return rpc->command( "listfunds"
				   , Json::Out()
					.start_object()
						.field("spent", true)
					.end_object()
		).then([txid_str, outnum](Jsmn::Object res) {
			if (!res.has("outputs") || !res["outputs"].is_array())
				return Ev::lift(false);
			for (auto out : res["outputs"]) {
				if ( !out.has("txid") || !out["txid"].is_string()
				  || !out.has("output") || !out["output"].is_number()
				  || !out.has("status") || !out["status"].is_string()
				   )
					continue;
				if ( std::string(out["txid"]) != txid_str
				  || std::uint32_t(double(out["output"])) != outnum
				   )
					continue;
				auto status = std::string(out["status"]);
				if (status == "confirmed" || status == "spent")
					return Ev::lift(true);
			}
			return Ev::lift(false);
		}).catching<RpcError>([](RpcError const& _) {
			return Ev::lift(false);
		});
	});
}

Ev::Io<bool> Env::broadcast_tx(Bitcoin::Tx n_tx) {
	auto tx = std::make_shared<Bitcoin::Tx>(std::move(n_tx));
	return Ev::yield().then([this, tx]() {
		/* Should not happen.  */
		if (!rpc)
			return Ev::lift(false);

		return rpc->command( "sendrawtransaction"
				   , Json::Out()
					.start_object()
						.field( "tx"
						      , std::string(*tx)
						      )
						.field( "allowhighfees"
						      , true
						      )
					.end_object()
		).then([](Jsmn::Object res) {
			return Ev::lift(true);
		}).catching<RpcError>([](RpcError const& _) {
			return Ev::lift(false);
		});
	});
}

Ev::Io<void> Env::logd(std::string msg) {
	return Boss::log( bus, Debug
			, "%s", msg.c_str()
			);
}
Ev::Io<void> Env::logi(std::string msg) {
	return Boss::log( bus, Info
			, "%s", msg.c_str()
			);
}
Ev::Io<void> Env::loge(std::string msg) {
	return Boss::log( bus, Warn
			, "%s", msg.c_str()
			);
}

}}}
