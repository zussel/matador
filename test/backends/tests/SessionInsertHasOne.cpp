#include "catch2/catch_test_macros.hpp"

#include "fixtures/SessionFixture.hpp"

#include "connection.hpp"

#include "matador/query/runtime/session.hpp"

#include "models/user.hpp"
#include "models/country.hpp"

using namespace matador;
using namespace matador::test;
using namespace matador::query;

TEST_CASE_METHOD(SessionFixture, "Test insert object with has_one relation lazy", "[session][insert][has_one][lazy]") {
  const auto result = schema.attach<user_identity>("users")
    .and_then( [this] { return schema.attach<user_session_identity>("user_sessions"); } )
    .and_then([this] { return manager.create(db); } );
  REQUIRE(result.is_ok());

  session ses({bus, test::connection::dns, 4}, schema);

  const auto u = make_object<user_identity>("user1", "password");
  auto us = make_object<user_session_identity>("session1", u);

  REQUIRE(u.is_transient());
  REQUIRE(us.is_transient());
  REQUIRE(ses.insert(us).is_ok());
  REQUIRE(us.is_persistent());
  REQUIRE(u.is_persistent());

  const auto user_result = ses.find<user_identity>(u->id);
  REQUIRE(user_result.is_ok());
  us = user_result.value()->session;
  REQUIRE(us->session_token == "session1");
}

TEST_CASE_METHOD(SessionFixture, "Test insert object with has_one relation eager", "[session][insert][has_one][eager]") {
  const auto result = schema.attach<country_identity>("countries")
    .and_then( [this] { return schema.attach<capital_identity>("capitals"); } )
    .and_then([this] { return manager.create(db); } );
  REQUIRE(result.is_ok());

  session ses({bus, test::connection::dns, 4}, schema);

  const auto ger = make_object<country_identity>("Germany");
  auto ger_cap = make_object<capital_identity>("Berlin", ger);

  REQUIRE(ger.is_transient());
  REQUIRE(ger_cap.is_transient());
  REQUIRE(ses.insert(ger_cap).is_ok());
  REQUIRE(ger_cap.is_persistent());
  REQUIRE(ger.is_persistent());

  const auto ger_result = ses.find<country_identity>(ger->id);
  REQUIRE(ger_result.is_ok());
  ger_cap = ger_result.value()->capital;
  REQUIRE(ger_cap->name == "Berlin");
}

TEST_CASE_METHOD(SessionFixture, "Test manual-key has_one resolves by owner ID", "[session][has_one][lazy][manual]") {
  const auto result = schema.attach<user>("users")
    .and_then([this] { return schema.attach<user_session>("user_sessions"); })
    .and_then([this] { return manager.create(db); });
  REQUIRE(result.is_ok());

  session insert_session({bus, test::connection::dns, 4}, schema);
  auto owner = make_object<user>(7, "owner", "password");
  auto other_owner = make_object<user>(99, "other", "password1");
  auto owner_without_session = make_object<user>(8, "empty", "password2");
  auto owner_session = make_object<user_session>(42, "owner-session", owner);
  auto unrelated_session = make_object<user_session>(7, "unrelated-session", other_owner);

  auto insert_result = insert_session.insert(owner);
  REQUIRE(insert_result.is_ok());
  insert_result = insert_session.insert(other_owner);
  REQUIRE(insert_result.is_ok());
  REQUIRE(insert_session.insert(owner_without_session).is_ok());
  REQUIRE(insert_session.insert(owner_session).is_ok());
  REQUIRE(insert_session.insert(unrelated_session).is_ok());

  session read_session({bus, test::connection::dns, 4}, schema);
  const auto owner_result = read_session.find<user>(7);
  REQUIRE(owner_result.is_ok());
  const auto& loaded_owner = owner_result.value();
  REQUIRE_FALSE(loaded_owner->session.has_primary_key());
  REQUIRE(loaded_owner->session.primary_key().is_null());
  auto loaded_session = loaded_owner->session.object();
  REQUIRE(loaded_session);
  REQUIRE(loaded_session->id == 42);
  REQUIRE(loaded_session->session_token == "owner-session");
  REQUIRE(loaded_owner->session.primary_key() == identifier(uint32_t{42}));

  const auto unrelated_result = read_session.find<user_session>(7);
  REQUIRE(unrelated_result.is_ok());
  auto loaded_unrelated = unrelated_result.value();
  REQUIRE(loaded_unrelated->session_token == "unrelated-session");
  REQUIRE(loaded_owner->session != loaded_unrelated);

  const auto reverse_result = read_session.find<user_session>(42);
  REQUIRE(reverse_result.is_ok());
  const auto& loaded_reverse = reverse_result.value();
  REQUIRE(loaded_reverse->user_.primary_key() == identifier(uint32_t{7}));
  REQUIRE(loaded_reverse->user_->id == 7);

  const auto empty_result = read_session.find<user>(8);
  REQUIRE(empty_result.is_ok());
  const auto& loaded_empty_owner = empty_result.value();
  REQUIRE(loaded_empty_owner->session.object() == nullptr);
  REQUIRE(loaded_empty_owner->session.primary_key().is_null());
}