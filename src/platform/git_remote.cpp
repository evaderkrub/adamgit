#include "platform/git_internal.h"
#include <algorithm>
namespace tpl::platform::git {
namespace {
struct Login { const app::Request& q; bool used=false; std::string url, rejected; };
git_remote_callbacks callbacks(Login& login) {
    git_remote_callbacks cb=GIT_REMOTE_CALLBACKS_INIT;
    cb.payload=&login;
    cb.credentials=[](git_credential** out,const char* url,const char* username,unsigned allowed,void* data) {
        auto& l=*static_cast<Login*>(data);
        if((allowed & GIT_CREDENTIAL_USERNAME) && username)return git_credential_username_new(out,username);
        if((allowed & GIT_CREDENTIAL_SSH_KEY) && !l.used) {
            l.used=true;
            return git_credential_ssh_key_from_agent(out,username?username:"git");
        }
        app::HostProject p;
        if(!l.q.credential_origin.empty() && (!app::parse_remote(l.url,p) || p.origin!=l.q.credential_origin))
            return static_cast<int>(GIT_PASSTHROUGH);
        if(l.used || l.q.token.empty() || !(allowed&GIT_CREDENTIAL_USERPASS_PLAINTEXT) ||
           !l.url.starts_with("https://") || l.url!=str(url)) return static_cast<int>(GIT_PASSTHROUGH);
        l.used=true;
        return git_credential_userpass_plaintext_new(out,l.q.username.empty()?"oauth2":l.q.username.c_str(),l.q.token.c_str());
    };
    cb.push_update_reference=[](const char*,const char* status,void* data) {
        if(status) static_cast<Login*>(data)->rejected=status;
        return 0;
    };
    return cb;
}
}
void clone(const app::Request& q,Repo& result) {
    Login login{q,false,q.value,{}};
    git_clone_options opts=GIT_CLONE_OPTIONS_INIT;
    opts.fetch_opts.callbacks=callbacks(login);
    check(git_clone(result.out(),q.value.c_str(),q.root.c_str(),&opts));
}
void transfer(git_repository* r,const app::Request& q) {
    Remote remote;
    check(git_remote_lookup(remote.out(),r,q.value.c_str()));
    bool push=q.action==app::Action::Push;
    const char* url=push ? git_remote_pushurl(remote) : nullptr;
    Login login{q,false,str(url ? url : git_remote_url(remote)),{}};
    if(push) {
        Ref head;
        check(git_repository_head(head.out(),r));
        if(!git_reference_is_branch(head)) throw std::runtime_error("Check out a local branch before pushing.");
        std::string full=git_reference_name(head);
        std::string spec=full+":"+full;
        char* ptr=spec.data();
        git_strarray specs{&ptr,1};
        git_push_options opts=GIT_PUSH_OPTIONS_INIT;
        opts.callbacks=callbacks(login);
        check(git_remote_push(remote,&specs,&opts));
        if(!login.rejected.empty()) throw std::runtime_error(login.rejected);
        Ref upstream;
        if(git_branch_upstream(upstream.out(),head)==GIT_ENOTFOUND)
            check(git_branch_set_upstream(head,(q.value+"/"+git_reference_shorthand(head)).c_str()));
    } else {
        if(q.action==app::Action::Pull) {
            Ref head,upstream; Buffer name;
            check(git_repository_head(head.out(),r));
            check(git_branch_upstream(upstream.out(),head));
            check(git_branch_remote_name(&name.value,r,git_reference_name(upstream)));
            if(q.value!=str(name.value.ptr)) throw std::runtime_error("Choose the remote tracked by the current branch.");
        }
        git_fetch_options opts=GIT_FETCH_OPTIONS_INIT;
        opts.callbacks=callbacks(login);
        check(git_remote_fetch(remote,nullptr,&opts,nullptr));
    }
}
}
