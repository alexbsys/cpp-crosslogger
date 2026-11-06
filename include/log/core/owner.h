// Which module's logger is the shared one (LOG_SHARED).
//
// By default the first module that logs creates the logger and every module
// loaded or logging later uses it. A module defined with DEFINE_LOGGER_OWNER
// takes the role over during its static initialization, even if other modules
// have logged already: it creates its own logger and the current one hands its
// configuration and factories over and forwards every call to it. Only the
// first owner counts. A current logger of an older version cannot hand over;
// the owner then simply uses it.
#ifndef LOGGER_CORE_OWNER_HEADER
#define LOGGER_CORE_OWNER_HEADER

#include <log/core/logger.h>
#include <log/logger_singleton.h>

namespace logging {
namespace detail {

#if LOG_SHARED
inline void mark_shared_owner() { shared_obj::set_shared_flags(0, shared_obj::kSharedFlagOwnerDefined); }

template <typename TSingleton>
inline void claim_shared_ownership(TSingleton& s) {
  if (shared_obj::shared_flags(0) & shared_obj::kSharedFlagOwnerDefined) return;  // somebody else owns it

  logger_interface* current = find_shared_logger();
  if (!current || (current == s.peek() && s.created_here())) {
    s.get();  // creates and publishes the logger if nobody did
    mark_shared_owner();
    return;
  }

  logger_interface* mine = s.make_instance();
  static_cast<logger*>(mine)->hold_output_for_hand_over();
  current->log_cmd(logger::kCmdHandOver, logger_verbose_mute, NULL, NULL, NULL, 0, mine, logger::kHandOverMagic);
  if (find_shared_logger() != mine) {  // an older logger ignored the request
    static_cast<logger*>(mine)->release_output_hold();
    mine->deref();
    s.get();
    return;
  }

  static_cast<logger*>(mine)->adopt_shared_page();
  s.adopt(mine);
  mark_shared_owner();
}
#else  /*LOG_SHARED*/
template <typename TSingleton>
inline void claim_shared_ownership(TSingleton&) {}
#endif /*LOG_SHARED*/

/** Static object of DEFINE_LOGGER_OWNER: claims the role while the module initializes. */
class owner_claim {
 public:
  template <typename TSingleton>
  explicit owner_claim(TSingleton* s) {
    claim_shared_ownership(*s);
  }
};

}  // namespace detail
}  // namespace logging

#endif /*LOGGER_CORE_OWNER_HEADER*/
