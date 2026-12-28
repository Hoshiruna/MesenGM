using Mesen.Config;
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Pipes;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;

namespace Mesen.Utilities
{
	public class SingleInstance : IDisposable
	{
		public static SingleInstance Instance { get; private set; } = new SingleInstance();

		private const string InstanceName = "a46696b7-2d1c-4cc5-a52f-40bcaf094aef";

		private Mutex? _mutex;
		private FileStream? _lockFileStream;

		private bool _disposed = false;
		private bool _firstInstance = false;

		public bool FirstInstance => _firstInstance || !ConfigManager.Config.Preferences.SingleInstance;

		// A second launch can arrive while the first window is still asking for a mode.
		private readonly TaskCompletionSource<Action<string[]>> _argumentHandler = new(TaskCreationOptions.RunContinuationsAsynchronously);

		public void SetArgumentHandler(Action<string[]> handler) => _argumentHandler.SetResult(handler);

		public void Init(string[] args)
		{
			if(OperatingSystem.IsLinux() && !RuntimeFeature.IsDynamicCodeSupported) {
				//Linux NativeAOT doesn't appear to work correctly here, use file lock instead
				try {
					_lockFileStream = File.Open(Path.Combine(ConfigManager.HomeFolder, "mesen.lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);
					_lockFileStream.Lock(0, 0);
					_firstInstance = true;
				} catch {
					_firstInstance = false;
				}
			} else {
				_mutex = new Mutex(true, "Global\\" + InstanceName, out _firstInstance);
			}

			if(_firstInstance || !ConfigManager.Config.Preferences.SingleInstance) {
				Task.Run(() => ListenForArguments());
			} else {
				PassArgumentsToFirstInstance(args);
			}
		}

		private bool PassArgumentsToFirstInstance(string[] args)
		{
			try {
				using(NamedPipeClientStream client = new NamedPipeClientStream(InstanceName))
				{
					using(StreamWriter writer = new StreamWriter(client)) {
						client.Connect(200);

						foreach(string argument in args) {
							string absPath;
							if(Path.IsPathRooted(argument)) {
								absPath = argument;
							} else {
								absPath = Path.GetFullPath(argument, Program.OriginalFolder);
							}

							if(File.Exists(absPath)) {
								//Send absolute path to the other instance, to ensure it can find
								//the file even though its startup folder might have been different
								writer.WriteLine(absPath);
							} else {
								writer.WriteLine(argument);
							}
						}
					}
				}
				return true;
			} catch(Exception ex) {
				Console.WriteLine("Error: " + ex.ToString());
			}

			return false;
		}

		private void ListenForArguments()
		{
			try {
				while(true) {
					using NamedPipeServerStream server = new NamedPipeServerStream(InstanceName);
					using StreamReader reader = new StreamReader(server);
					server.WaitForConnection();

					List<string> args = new List<string>();
					while(server.IsConnected) {
						string? arg = reader.ReadLine();
						if(!string.IsNullOrWhiteSpace(arg)) {
							args.Add(arg);
						} else {
							server.Disconnect();
							break;
						}
					}

					_ = DispatchArguments(args.ToArray());
				}
			} catch(Exception ex) {
				Console.WriteLine("ListenForArguments error: " + ex.ToString());
			} finally {
				Thread.Sleep(10000);
				Task.Run(() => ListenForArguments());
			}
		}

		private async Task DispatchArguments(string[] args)
		{
			Action<string[]> handler = await _argumentHandler.Task;
			handler(args);
		}

		#region IDisposable

		protected virtual void Dispose(bool disposing)
		{
			if(!_disposed) {
				if(_mutex != null) {
					if(_firstInstance) {
						_mutex.ReleaseMutex();
					}
					_mutex.Dispose();
					_mutex = null;
				}
				_lockFileStream = null;
				_disposed = true;
			}
		}

		~SingleInstance()
		{
			Dispose(false);
		}

		public void Dispose()
		{
			Dispose(true);
			GC.SuppressFinalize(this);
		}
		#endregion
	}
}
