#!/usr/bin/env python3
"""Initialize an empty server DB without putting the password in argv, env or files."""
import argparse,getpass,json,pathlib,subprocess,sys
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--server',required=True,type=pathlib.Path)
parser.add_argument('--database',required=True,type=pathlib.Path)
parser.add_argument('--auth-key-file',type=pathlib.Path)
parser.add_argument('--username',default='admin')
parser.add_argument('--display-name',default='管理员')
args=parser.parse_args()
password=getpass.getpass('管理员密码（至少12个字符）：')
if password!=getpass.getpass('再次输入：'):sys.exit('两次输入不一致，未执行初始化。')
command=[str(args.server.resolve()),'--database',str(args.database.resolve()),'--initialize-admin',args.username]
if args.auth_key_file:command+=['--auth-key-file',str(args.auth_key_file.resolve())]
result=subprocess.run(command,input=json.dumps({'password':password,'display_name':args.display_name},ensure_ascii=False),text=True,encoding='utf-8',capture_output=True)
password=None
sys.stdout.write(result.stdout);sys.stderr.write(result.stderr)
sys.exit(result.returncode)
