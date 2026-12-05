using System;
using System.IO;
using System.Security.Cryptography;

namespace RSModsPlus.MachineLearning
{
	public static class EmbeddedModel
	{
		private const string RESOURCE_NAME = "RSModsPlus.MachineLearning.FretNet.onnx";
		// Bass arrangements: same input/output contract, string slots 0..3 = E1 A1 D2 G2.
		private const string BASS_RESOURCE_NAME = "RSModsPlus.MachineLearning.FretNetBass.onnx";

		// The model's ONNX bytes, in memory only. The helper exe embeds them encrypted (Helper/EncryptModels.ps1).
		public static byte[] ReadBytes(bool bass = false)
		{
			var stored = ReadResource(bass ? BASS_RESOURCE_NAME : RESOURCE_NAME);
#if ENCRYPTED_MODELS
			return Decrypt(stored);
#else
			return stored;
#endif
		}

		public static string GetSha256(bool bass = false)
		{
			using (var algorithm = SHA256.Create())
			{
				return BitConverter.ToString(algorithm.ComputeHash(ReadBytes(bass))).Replace("-", "").ToLowerInvariant();
			}
		}

		private static byte[] ReadResource(string name)
		{
			using (var stream = typeof(EmbeddedModel).Assembly.GetManifestResourceStream(name))
			{
				if (stream == null) throw new InvalidOperationException("The Rocksmith Audio Bridge library does not contain its FretNet model.");
				if (stream.Length == 0) throw new InvalidOperationException("The embedded FretNet model is empty.");

				using (var buffer = new MemoryStream())
				{
					stream.CopyTo(buffer);
					return buffer.ToArray();
				}
			}
		}

#if ENCRYPTED_MODELS
		private const int IV_BYTES = 16;
		private const int TAG_BYTES = 32;

		// [IV][AES-256-CBC ciphertext][HMAC-SHA256 of IV + ciphertext], as EncryptModels.ps1 writes it. A model that fails
		// the HMAC check is refused rather than handed to ONNX Runtime.
		private static byte[] Decrypt(byte[] stored)
		{
			if (stored.Length < IV_BYTES + 16 + TAG_BYTES) throw new InvalidOperationException("The embedded FretNet model is damaged.");

			var key = new byte[ModelKey.Masked.Length];
			for (var index = 0; index < key.Length; index++)
			{
				key[index] = (byte)(ModelKey.Masked[index] ^ ModelKey.Mask[index]);
			}

			try
			{
				var bodyLength = stored.Length - TAG_BYTES;
				using (var hmac = new HMACSHA256(new ReadOnlySpan<byte>(key, 32, 32).ToArray()))
				{
					var expected = hmac.ComputeHash(stored, 0, bodyLength);
					var actual = new ReadOnlySpan<byte>(stored, bodyLength, TAG_BYTES);
					if (!CryptographicOperations.FixedTimeEquals(expected, actual))
						throw new InvalidOperationException("The embedded FretNet model is damaged.");
				}

				using (var aes = Aes.Create())
				{
					aes.Key = new ReadOnlySpan<byte>(key, 0, 32).ToArray();
					aes.IV = new ReadOnlySpan<byte>(stored, 0, IV_BYTES).ToArray();
					aes.Mode = CipherMode.CBC;
					aes.Padding = PaddingMode.PKCS7;
					using (var decryptor = aes.CreateDecryptor())
					{
						return decryptor.TransformFinalBlock(stored, IV_BYTES, bodyLength - IV_BYTES);
					}
				}
			}
			finally
			{
				Array.Clear(key, 0, key.Length);
			}
		}
#endif
	}
}
